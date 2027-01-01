@ arm_mem.S -- memcpy for the Cortex-A7's NEON: 64 bytes at a time. The toolchain's own goes word by word, and matrices, vertices, sound and
@ texels are copied all the time.
    .syntax unified
    .arch armv7-a
    .fpu neon
    .text
    .arm
    .global memcpy
    .type memcpy, %function
    .align 5
memcpy:
    mov     ip, r0
    subs    r2, r2, #64
    blo     2f
1:  pld     [r1, #192]
    vld1.8  {d0-d3}, [r1]!
    vld1.8  {d4-d7}, [r1]!
    subs    r2, r2, #64
    vst1.8  {d0-d3}, [ip]!
    vst1.8  {d4-d7}, [ip]!
    bhs     1b
2:  tst     r2, #32
    beq     3f
    vld1.8  {d0-d3}, [r1]!
    vst1.8  {d0-d3}, [ip]!
3:  tst     r2, #16
    beq     4f
    vld1.8  {d0-d1}, [r1]!
    vst1.8  {d0-d1}, [ip]!
4:  tst     r2, #8
    beq     5f
    vld1.8  {d0}, [r1]!
    vst1.8  {d0}, [ip]!
5:  tst     r2, #4
    beq     6f
    ldr     r3, [r1], #4
    str     r3, [ip], #4
6:  lsls    r2, r2, #31
    ldrhcs  r3, [r1], #2
    strhcs  r3, [ip], #2
    ldrbmi  r3, [r1]
    strbmi  r3, [ip]
    bx      lr
    .size memcpy, . - memcpy
    .section .note.GNU-stack,"",%progbits
