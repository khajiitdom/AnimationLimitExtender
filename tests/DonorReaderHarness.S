# SysV test adapter. Capture the output flags before touching other registers.
.intel_syntax noprefix
.text
.global invokeReader
invokeReader:
    push rbx
    push r13
    mov rbx,rsi
    mov rax,r8
    jmp rdi
.global readerReturn
readerReturn:
    setz BYTE PTR [r9]
    mov rax,r13
    pop r13
    pop rbx
    ret
.section .note.GNU-stack,"",@progbits
