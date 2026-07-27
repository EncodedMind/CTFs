# Wasm 3

We had an extensive discussion with our obfuscation experts, and finally believe we have an uncrackable solution. [Check it out](http://shell.hackintro.di.uoa.gr:6342/).

## Initial Setup & Reconnaissance

Repeating what we did in the Wasm 1 and Wasm 2 challenges:
Navigate to Dev Tools (`F12`)  -> **Sources** -> **wasm** and download the `.wasm` file.

First, we identify that the input is validated by the following line in `index.js`:

```javascript
var flag = Module.ccall('check', 'string', ['string'], [guess_str]);

```

We examine the WebAssembly, noticing the `_check` function. In previous challenges, this function simply checked for various constant values. For this challenge, however, the `check` function of the WebAssembly is enormous, sometimes including more than 20 nested blocks! It is impossible to understand what this function is doing at a glance. Therefore, we download this file by right-clicking on it in Dev Tools to examine it further locally. We rename it to [`wasm3.wasm`](wasm3.wasm).

## Decompilation

We will use a tool named [`wasm2c`](https://github.com/WebAssembly/wabt/blob/main/wasm2c/README.md), which can decompile a `.wasm` file back into its origin in C. This produces the files [`wasm3.h`](wasm3.h) and [`wasm3.c`](wasm3.c).

```bash
wasm2c wasm3.wasm -o wasm3.c

```

While [`wasm3.c`](wasm3.c) is somewhat clearer, it has still kept the temporary variables (e.g., `w2c_i0`, `w2c_i1`, etc.), and it is not yet clear what the program does. However, this file gives us a few pieces of crucial information:

* We notice that there is an implementation of the [`malloc`](wasm3.c#L665) and [`free`](wasm3.c#L3972) functions. The implementation is massive, as expected.
* There is also a huge bytecode array named [`data_segment_data_0`](wasm3.c#L6043).

## Analyzing the Checker

Moving on, we isolate the [`check`](wasm3.c#L351)  function to examine its functionality. For better understanding, we will move it to another file named [`check.c`](check.c).

Now comes the hardest part: examining each variable and trying to compact the code to understand what the function does. First of all, we are able to identify that the function [`w2c_f35`](wasm3.c#L5349) is equivalent to `strdup` (there are signs like `malloc` and `memcpy` inside), while the function [`w2c_f32`](wasm3.c#L5265) is equivalent to `strlen`.

On [line 367 of `wasm3.c`](wasm3.c#L367), what the program does is check if the length of the given string is exactly 20 bytes (characters) long. This gives us very important new information: **The required flag is 20 characters long!**

## The Virtual Machine

After doing the extremely painful work of trying to identify what each variable does, we can rewrite the `check` function in a more readable way (which resulted in our [`check.c`](check.c) file).

This very weird function loads data from that huge data segment (resembling a memory) and has a loop that checks each character. It has a program counter variable and a validation routine. It decodes the data from the data segment and proceeds with execution, storing temporary results in another memory location. This looks pretty much like the architecture of a computer. In fact, what we have here is a **Virtual Machine**!

At first, it seems very odd, but we can find more information about it here: [WAVM](https://wavm.github.io/).

## Working Around the Complexity

Now, another painful step would be to execute the function step-by-step, looking at the bytecode and noting the progress of all the variables. This would again be extremely painful. Thankfully, the hint of the challenge states:

> *"You should look for ways to work around the complexity of the checker."*

The "checker" is this function we are examining. So, we will not examine it further. Instead, we will use it as a black box!

Since the function only returns `True` or `False` based on whether the given string is the expected one, we can rewrite this function to guarantee only this functionality. Therefore, the whole `Z_envZ_memory` is useless now, but we will still need the bytecode.

The easiest way to do this is by moving the function into a very simplistic Python script ([`check.py`](check.py)). This brings the function down to its simplest version possible, using a `bytearray` as temporary memory. We had to be very careful during the conversion into Python, but the process was simpler than trying to understand what the function does in the first place.

## The Side-Channel Attack

Now we have successfully created a simple function in Python that checks if a given string equals the expected secret! Here comes the tricky part: How can we use it to actually retrieve the intended input string?

Since we know we can only give 20 characters, how do we know what string to give to guess the correct one? Brute-forcing wouldn't work here. There are 26 letters, so including capitals gives us 26 * 2 = 52 possibilities. We also have 10 digits and one symbol (I noticed that all flags across all challenges contain only the `_` symbol, and no others). Therefore, the total possible strings are (52 + 10 + 1)^20, which is a number large enough to guarantee that the program will finish long after the homework deadline! :)

We must try and validate the string character-by-character. We should not forget that the fact that we are using the function as a "black box" doesn't mean that we cannot edit it at all!

The key idea is that if a character is wrong, it goes to opcode 8 and stops. But if it is correct, it keeps looping. Therefore, if a character is correct, it will "loop more" than a wrong character. We can exploit this by counting how many times a string caused the function to loop.

This is done by adding a new variable, `instruction_counter`, and making sure that it will also be returned as a result of the function, alongside the validation flag (`True`/`False`).

## Execution & Extraction

Now, to test a single character, here is the trick:
We will test all 63 characters for every position. We examine a character and fill the next ones with a random character (e.g., `*`).

Each string we are testing for a position will return a value (number of instructions executed). The one that executed the most instructions is the correct one, since it forced the function to test the following character as well.

This will be an issue for the last character, of course. For the last character, we are counting on the boolean result of the function. When it returns `True`, we can hold this character. This returns the final correct character, and we can get the flag.

The extracted flag is: `vm5_all_the_w4y_down`

Therefore, we type in this flag for the secret, and we get the message:
`Congrats! Here is your flag: vm5_all_the_w4y_down`

## Successful Invocation

[![asciicast](https://asciinema.org/a/rfYLb12uUaNqTqHs.svg)](https://asciinema.org/a/rfYLb12uUaNqTqHs)
