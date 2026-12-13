; Combined entry stubs. First instruction is _start at the load address.
; Each stub is 32 bytes: load the target, branch, five NOPs.
        .section .text._start,"ax"
        .globl  _start
        .globl  stub_draw
_start:
stub_draw:
        MVKL    .S2 c_draw, B0
        MVKH    .S2 c_draw, B0
        B       .S2 B0
        NOP     5

        .globl  stub_body
        .align  5
stub_body:
        MVKL    .S2 c_body, B0
        MVKH    .S2 c_body, B0
        B       .S2 B0
        NOP     5

        .globl  stub_key
        .align  5
stub_key:
        MVKL    .S2 c_key, B0
        MVKH    .S2 c_key, B0
        B       .S2 B0
        NOP     5

        .globl  stub_knob
        .align  5
stub_knob:
        MVKL    .S2 c_knob, B0
        MVKH    .S2 c_knob, B0
        B       .S2 B0
        NOP     5

        .globl  stub_pad
        .align  5
stub_pad:
        MVKL    .S2 c_pad, B0
        MVKH    .S2 c_pad, B0
        B       .S2 B0
        NOP     5
