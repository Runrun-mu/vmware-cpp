.text
.align 2
.globl _AdapterEntry
_AdapterEntry:
  stp x29, x30, [sp, #-16]!
  mov x29, sp
  sub sp, sp, #304

  mov x9, sp

  stp x0, x1, [x9, #0]
  stp x2, x3, [x9, #16]
  stp x4, x5, [x9, #32]
  stp x6, x7, [x9, #48]

  str q0, [x9, #64]
  str q1, [x9, #80]
  str q2, [x9, #96]
  str q3, [x9, #112]
  str q4, [x9, #128]
  str q5, [x9, #144]
  str q6, [x9, #160]
  str q7, [x9, #176]

  str x12, [x9, #192]
  add x10, x29, #16
  str x10, [x9, #200]

  mov x0, x9
  bl _AdapterDispatch

  mov x9, sp
  ldp x0, x1, [x9, #208]
  ldr q0, [x9, #224]
  ldr q1, [x9, #240]
  ldr q2, [x9, #256]
  ldr q3, [x9, #272]
  ldr x8, [x9, #288]

  add sp, sp, #304
  ldp x29, x30, [sp], #16
  ret
