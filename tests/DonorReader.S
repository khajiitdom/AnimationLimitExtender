# Windows x64, Skyrim 1.6.1170. Enter after the original bounds check.
# Only r13 and arithmetic flags are outputs. No calls or stack activity.
# The first 32 bytes of data match ReaderTelemetry. No mutable instructions.
.intel_syntax noprefix
.text
start:
    mov r13,[rax+rcx*8]
    cmp DWORD PTR [rip+armed],1
    jne finish
    cmp rbx,[rip+clip]
    jne finish
    cmp rdx,[rip+bindingSet]
    jne finish
    cmp rax,[rip+slots]
    jne finish
    cmp ecx,[rip+targetIndex]
    jne finish
    cmp cx,[rbx+0x70]
    jne finish
    test r13,r13
    je finish
    cmp r13,[rip+targetWrapper]
    jne finish
    mov r13,QWORD PTR gs:0x30
    cmp r13,[rip+thread]
    jne fallback
    mov r13d,[rip+donorIndex]
    cmp r13d,[rdx+0x18]
    jae fallback
    mov r13,[rax+r13*8]
    cmp r13,[rip+donorWrapper]
    jne fallback
    mov r13,[r13+0x10]
    cmp r13,[rip+donorBinding]
    jne fallback
    mov r13,[r13+0x18]
    cmp r13,[rip+donorAnim]
    jne fallback
    mov r13,[rax+rcx*8]
    mov r13,[r13+0x10]
    test r13,r13
    je fallback
    cmp r13,[rip+donorBinding]
    je fallback
    mov r13,[r13+0x18]
    test r13,r13
    je fallback
    cmp r13,[rip+donorAnim]
    je fallback
    # A single thread owns the gate. Atomic bit-test consumes it once,
    # including when shutdown has just disarmed it.
    lock btr DWORD PTR [rip+armed],0
    jnc fallback
    mov r13,[rip+donorWrapper]
    lock inc DWORD PTR [rip+matches]
    jmp finish
fallback:
    mov r13,[rax+rcx*8]
finish:
    mov [rip+selected],ecx
    lock inc DWORD PTR [rip+hits]
    test r13,r13
    jmp QWORD PTR [rip+resume]
    .org 288,0x90
resume: .quad 0
    .org 304,0
hits: .long 0
selected: .long 0
    .zero 24
armed: .long 0
matches: .long 0
clip: .quad 0
bindingSet: .quad 0
slots: .quad 0
thread: .quad 0
targetIndex: .long 0
donorIndex: .long 0
targetWrapper: .quad 0
donorWrapper: .quad 0
donorBinding: .quad 0
donorAnim: .quad 0
