static u32 w2c__check(u32 input) {
  u32 saved_sp = 0;
  u32 frame = 0;
  u32 pc = 0;
  u32 opcode_addr = 0;
  u32 work_index = 0;
  u32 state = 0;
  u32 input_cursor_slot = 0;
  u32 input_cursor = 0;
  u32 return_value = 0;

  FUNC_PROLOGUE;

  saved_sp = w2c_g6;
  w2c_g6 += 272u;

  input_cursor = strdup(input);
  if (strlen(input_cursor) != 20u) {
    w2c_g6 = saved_sp;
    FUNC_EPILOGUE;
    return 0u;
  }

  frame = saved_sp;

  /* Zero the first few locals in the frame. */
  i32_store(Z_envZ_memory, (u64)(frame + 0u), 0u);
  i32_store(Z_envZ_memory, (u64)(frame + 4u), 0u);
  i32_store(Z_envZ_memory, (u64)(frame + 8u), 0u);

  /* Keep a copy of the original input pointer in the frame. */
  input_cursor_slot = frame + 268u; // 12 bytes for 3 variables + 256 bytes for the working buffer
  i32_store(Z_envZ_memory, (u64)(input_cursor_slot), input); // our input lies on the start of frame + 268

  pc = 0u;
  work_index = 0u;
  state = 0u;

  for (;;) {
    u32 opcode;

    /*
     * state is a tiny dispatcher flag:
     *   1 -> finish and return success
     *   2 -> finish and return failure
     *   0 -> keep interpreting the next opcode
     */
    switch (state & 3u) {
      case 1u:
        goto done;
      case 2u:
        goto done;
      default:
        break;
    }

    opcode_addr = 1024u + (pc * 4u);
    opcode = i32_load(Z_envZ_memory, (u64)(opcode_addr)); // Look at init_memory, 1024 -> data_segment_data_0 (of size 4077)
    // 1st it: Loads 0x02, 0x00, 0x00, 0x00 for the first opcode, which is 2 in little-endian
    // 2nd it: Loads 0x03, 0x00, 0x00, 0x00 for the second opcode, which is 3 in little-endian

    switch (opcode) {
      case 0u:
        /* Halt and accept. */
        pc += 1u;
        state = 1u;
        break;

      case 1u: {
        /* Write a literal byte into the working buffer. */
        u32 dst = frame + 12u + work_index;
        u32 literal = i32_load(Z_envZ_memory, (u64)(1028u + (pc * 4)));
        i32_store8(Z_envZ_memory, (u64)(dst), literal);
        pc += 2u;
        break;
      }

      case 2u:
        /* Load the next immediate into the working index register. */
        work_index = i32_load(Z_envZ_memory, (u64)(1028u + (pc * 4)));
        // 1st it: loads 0x00, 0x00, 0x00, 0x00, which is 0 in little-endian
        pc += 2u;
        break;

      case 3u: {
        /* Copy the next input byte into the working buffer. */
        u32 dst = frame + 12u + work_index;
        // + 12 to get to the first of the 256 bytes of the working buffer, then + work_index to get to the current slot in the working buffer
        u32 src = i32_load(Z_envZ_memory, (u64)(input_cursor_slot));
        i32_store(Z_envZ_memory, (u64)(input_cursor_slot), src + 1u);
        i32_store8(Z_envZ_memory, (u64)(dst), i32_load8_s(Z_envZ_memory, (u64)(src)));
        pc += 1u;
        break;
      }

      case 4u: {
        /* Copy one byte from another slot in the working buffer. */
        u32 dst = frame + 12u + work_index;
        u32 src_index = i32_load(Z_envZ_memory, (u64)(1028u + (pc * 4)));
        u32 src = frame + 12u + src_index;
        i32_store8(Z_envZ_memory, (u64)(dst), i32_load8_s(Z_envZ_memory, (u64)(src)));
        pc += 2u;
        break;
      }

      case 5u: {
        /* Increment the byte at the current working slot. */
        u32 addr = frame + 12u + work_index;
        i32_store8(Z_envZ_memory, (u64)(addr), i32_load8_s(Z_envZ_memory, (u64)(addr)) + 1u);
        pc += 1u;
        break;
      }

      case 6u: {
        /* Decrement the byte at the current working slot. */
        u32 addr = frame + 12u + work_index;
        i32_store8(Z_envZ_memory, (u64)(addr), i32_load8_s(Z_envZ_memory, (u64)(addr)) - 1u);
        pc += 1u;
        break;
      }

      case 7u: {
        /* Branch if the current working byte is zero. */
        u32 addr = frame + 12u + work_index;
        if (i32_load8_s(Z_envZ_memory, (u64)(addr))) {
          pc += 3u;
        } else {
          u32 branch_hi = i32_load(Z_envZ_memory, (u64)(1032u + (pc * 4)));
          u32 branch_lo = i32_load(Z_envZ_memory, (u64)(1028u + (pc * 4)));
          pc = branch_hi | (branch_lo << 8u);
        }
        break;
      }

      case 8u:
        /* Halt and reject. */
        pc += 1u;
        work_index = pc;
        state = 2u;
        return_value = 2u;
        break;

      default:
        /* Unknown opcode: keep interpreting. */
        break;
    }
  }

done:
  i32_store(Z_envZ_memory, (u64)(frame + 8u), state);
  i32_store(Z_envZ_memory, (u64)(frame + 0u), work_index);
  i32_store(Z_envZ_memory, (u64)(frame + 4u), input);
  w2c_g6 = saved_sp;

  FUNC_EPILOGUE;
  return input_cursor;
}