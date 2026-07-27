# Attack-Defense CTF Competition Write-up

This write-up details the methodology and results for the 3rd homework of the Department of Informatics and Telecommunications (DIT) course, ["Introduction to Computer Security"](https://hackintro.github.io/). The task involved participating in an Attack-Defense Capture The Flag (CTF) competition among teams of students from the department.

---

## Project Description 

The competition was designed as a combined [blue team](https://en.wikipedia.org/wiki/Blue_team_(computer_security)) and [red team](https://en.wikipedia.org/wiki/Red_team) exercise, modeled after a simplified version of [DEF CON](https://en.wikipedia.org/wiki/DEF_CON).

Each team was granted unprivileged access to a Linux box hosting a specific set of vulnerable services. Our objective was to defend our own services while simultaneously demonstrating attacks against the identical services hosted by other teams over the network. Our services needed to remain fully operational during the entire event, as outages resulted in penalties.

Unlike Jeopardy-style CTFs, this competition required us to exploit services continuously across time. The event lasted for 48 hours, divided into 15-minute windows. During each window, the flags within the boxes were refreshed (one flag per service).

### Goals

- **Maintain Availability (SLA):** Ensure our services were operational and functionally identical to the original provided versions (excluding the patched vulnerabilities). During every time window, our services were evaluated for functionality. Failing these checks broke the Service Level Agreement (SLA) and was penalized heavily.
- **Defend Flags:** Prevent other teams from stealing our flags by patching vulnerabilities. We were allowed to patch security flaws, provided all core functionality was preserved. 
- **Attack and Capture:** Exploit the services of other teams to capture and submit their flags. Because flags rotated every 15 minutes, we could submit multiple flags for a single service by maintaining consistent exploitation across time windows.

### Scoring 

For every service, within each time window, scores were awarded based on the following criteria:
- **Gaining a flag:** +6 points.
- **Losing a flag:** -6 points.
- **SLA Maintenance:** Up to +42 points per window for keeping the service running without loss of functionality. This was scaled by a `patch_score` between 0 and 1 (larger, more intrusive patches resulted in lower scores).

---

## Results 

At the end of the event, our team finished in **4th place out of 18 teams**, scoring a total of **94,593 points** and successfully executing **6,000 attacks**. Detailed statistics can be found [here](https://ctf.hackintro.di.uoa.gr/leaderboard), along with a real-time attack [visualization](https://ctf.hackintro.di.uoa.gr/?window=191).

It is worth noting that for the majority of the contest, our team consistently ranked within the top 3 teams for per-window score deltas. 

![Per-window score delta graph](./Screenshot.png)

---

## Service Analysis & Exploitation

Before the competition began, our team prepared various useful scripts and tools for packet inspection and automation, including [Tulip](https://github.com/OpenAttackDefenseTools/tulip) and custom flag submitter. The methodology for analyzing, exploiting, and patching our primary targets is detailed below.

### Bingo

**Port:** 8006  
**Protocol:** TCP (raw socket, sends DjVu file, receives ExifTool output)  
**Vulnerability:** Remote Code Execution (RCE) via ExifTool DjVu ANTa annotation `eval` injection (Based on a patched variant of CVE-2021-22204).

#### Overview
The Bingo service listens on port 8006, accepts a raw DjVu image file over TCP, pipes it through a custom ExifTool binary (`/opt/services/bingo/bingo`), and returns the metadata output. The flag is stored at `/opt/services/bingo/key`.

#### Vulnerability Analysis
The vulnerability exists in `/opt/services/bingo/lib/Image/ExifTool/DjVu.pm` inside the `ParseAnt()` function. When parsing a quoted string token, the logic intended to stop reading upon encountering a closing quote `"` unless it was escaped. However, due to Perl's `$` anchor matching *before* a newline, a trailing `\<newline>` bypassed the check, causing the parser to absorb subsequent code into the token. 

Additionally, a CTF-specific patch attempted to sanitize the token before passing it to `eval qq{"$tok"};`. Unfortunately, the regex `\\(.)` used for escaping did not include the `/s` modifier, meaning the dot `.` did not match newlines. Thus, the payload `\<newline>` passed through unescaped and was executed by `eval`.

#### Exploit Strategy
We crafted a DjVu file with a malicious ANTa chunk. The `Copyright` metadata field was injected with the following raw bytes:
```python
b'(metadata\n (Copyright "\\\n" . (system \'cat /opt/services/bingo/key\') . \\\n"b"))'

```

When parsed, the resulting string executed `system('cat /opt/services/bingo/key')`, outputting the flag directly to the client. This payload was originally discovered by analyzing PCAP captures from Team 05 (10.219.255.18) via Tulip, which we subsequently reverse-engineered.

#### Patch & Defense

We applied two fixes to `DjVu.pm`:

1. **Strict End-of-String Matching:** Changed the regex from `last unless $tok =~ /(\\+)$/` to `last unless $tok =~ /(\\+)\z/`. The `\z` anchor strictly matches the true end of the string, preventing the newline bypass.
2. **Regex Newline Inclusion:** Updated the sanitization regex to `s{\\(.|\n)|...}` so that newlines are properly escaped before reaching `eval`.

---

### Bitclicker

**Port:** 8003

**Protocol:** HTTP (Flask Web App)

#### Overview

Bitclicker is a Bitcoin mining simulator. Users register, mine BTC using USD (energy), convert BTC back to USD, and can ultimately purchase a "Flag" item for $300. The flag is read directly from `./key`.

#### Vulnerability Analysis

1. **Session Hijacking:** The `SECRET_KEY` was loaded from a local `.flask_secret` file. Teams that suffered path traversal or LFI attacks had their secret stolen, allowing attackers to forge session cookies for high-balance users and buy the flag instantly.
2. **Session Persistence Logic Flaw:** In `public/views.py`, re-registering a user while already authenticated reset the account's USD to $100 but *preserved the BTC balance*. This allowed an attacker to loop registrations, mine BTC for free, accumulate 1.5 BTC, convert it to $300 USD, and buy the flag.
3. **RNG Oracle Leak:** The energy cost returned by the API was generated using `random.seed(get_flag())`. Since the cost was deterministic and seeded by the flag itself, the flag could be brute-forced without ever purchasing it.

#### Exploit Strategy

We utilized a multi-staged approach:

1. **Primary:** Reused stolen cookies to send a `GET /users/buy/Flag` request.
2. **Fallback:** Automated the USD reset loop via registration, mined 1.5 BTC, converted it, and bought the flag.
3. **Persistence:** Registered a backdoor account (`svc_monitor`) on all 17 target databases early in the game to bypass registration steps in future rounds.

#### Patch & Defense

* **Logic Fix:** Moved the USD reset update inside an `if not current_user.is_authenticated:` block to prevent session abuse.
* **RNG Fix:** Removed the flag as the random seed in `get_energy_cost()`, opting for secure randomness.
* **Secret Protection:** Restricted permissions on `.flask_secret` (`chmod 600`).

---

### Cherokee

**Port:** 8002

**Protocol:** HTTP (C Binary)

#### Overview

Cherokee serves static files from `./www-data/` and protects a secret `./key` file used for authentication (which is also the flag).

#### Vulnerability Analysis

The server sanitizes raw URLs for path traversal by blocking `../`, `/..`, `..\`, and `\..`. However, it fails to check for URL-encoded traversal patterns before decoding. Sending `/%2e%2e/key` bypassed the filter, was subsequently decoded to `/../key` by the server, and returned the flag.

#### Exploit Strategy

Standard tools like `curl` automatically normalize `%2e` before transmitting. We wrote a raw Python socket script to maintain the percent-encoding in the HTTP request:

```http
GET /%2e%2e/key HTTP/1.1
Host: <target>:8002
Connection: close

```

#### Patch & Defense

We patched the stripped 64-bit ELF binary directly using Ghidra:

1. Located 8 bytes of free null space in `.rodata` at `0x403018`.
2. Wrote the string `%2e%2e\0` into this space.
3. Redirected the 4th `strstr` check (which originally checked the redundant `\..` Windows-style path) to point to our new `%2e%2e` string at `0x403018`.
This minimal, 7-byte patch preserved the binary size and maximized our SLA score.

---

### Muzac

**Port:** 8001

**Protocol:** TCP (C Binary)

#### Overview

Muzac is an audio visualizer service. It contained two independent vulnerabilities: an Out-Of-Bounds (OOB) write and an undocumented backdoor.

#### Vulnerability Analysis

1. **OOB Write:** The `do_analysis()` function divides a user-supplied `rate` by 2 to use as an array index for `dft[]`. By supplying a negative `rate` (e.g., `-320`), the index became negative, allowing us to walk backward up the BSS segment and overwrite the `bar` function pointer with the address of `system@plt`.
2. **Hidden Backdoor:** Sending the undocumented command `f` invoked `check_key()`, which prompted for the flag. If the provided flag matched the actual key, the service spawned a `/bin/sh` shell.

#### Exploit Strategy

We utilized a two-pass OOB write (rate `-320`, then `-318`) to write the exact bytes of `system@plt` (`0x080485e0`) into the function pointer. Once overwritten, the normal execution of `print_spectrum()` called `system()` instead. We then passed `cat ./key\n` through standard input to retrieve the flag.

#### Patch & Defense

* **OOB Fix:** In Ghidra, we modified the branch at `0x08048a57` from `JNZ` to `JG` (Jump if Greater) to prevent negative inputs from proceeding to the array index calculation.
* **Backdoor Fix:** We NOPed out the 5-byte `CALL system` instruction inside `check_key()` (`0x080490b9`). Even if an attacker guessed the key, the service simply returned normally instead of dropping a shell.

---

### Other Services (Bondbay, Connect-Four, SecureBGP, Teis, Thompson)

For the remaining services, attack payloads were primarily discovered by continuously analyzing PCAP captures through Tulip. Once we identified the vectors other teams were using against us, we successfully reproduced the payloads, verified them against a few targets, and integrated them into `exploit.py` scripts.

---

## Global Strategies & Tooling

Our infrastructure relied heavily on automation and monitoring:

* **[Suricata](https://docs.suricata.io/en/suricata-7.0.14/manpages/suricata.html):** Used for live traffic monitoring and PCAP file analysis.
* **[Tulip](https://github.com/OpenAttackDefenseTools/tulip):** A critical flow analyzer that allowed us to visualize Attack/Defense traffic.
* **Manager Pipeline:** For every service, we maintained an `exploit.py` script in a dedicated directory, which would send the exploit to an IP address, passed as an argument. A master `manager.py` script executed all `exploit.py` files, for all services, looping through all competitor IPs. Captured flags were aggregated into a `flags.txt` file, which a `flagSubmitter.py` script automatically flushed to the scoring server.
* **Persistence:** We successfully planted our SSH keys in the `~/.ssh/authorized_keys` files of several opponent service accounts. This provided invaluable intelligence regarding how other teams were patching their binaries and structuring their attacks.

### Delegation of Duties

During the 48-hour event, the system was left unsupervised for a total of only 3 to 4 hours. For the vast majority of the time, all six members were actively collaborating, discussing network findings, and triaging vulnerabilities. Upon discovering something new, the team would split to work on multiple services simultaneously. Afterwards, we would discuss our work and agree before deploying an exploit or applying a patch.

---

## Lessons Learned

* **The Value of Early Persistence:** Services like `muzac` and `bitclicker` contained design flaws that allowed for persistent backdoors and cookie manipulation. Several teams successfully planted these early in the competition. By the time we deployed our own backdoors, most teams had already patched those services, resulting in a significant loss of potential points.
* **Infrastructure Reliability:** On the second day, our `crontab` failed to execute the manager and submitter scripts automatically. This forced us to run the exploit loops manually until we diagnosed the issue, costing us critical points during the windows our automation was down.
* **Automation Integrity & Organization:** For a few windows, we accidentally saved the `cherokee` exploit script inside the `connect-four` directory. Because our manager script blindly executed whatever was in the folder, we were firing the wrong payload at the wrong service! This simple organizational mistake cost us several rounds of points before we caught it.

![Oops!](./Screenshot2.png)