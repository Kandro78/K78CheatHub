; Frame (the hooked function) records the volatile registers it gets at entry into g_probe, then jumps to the C body.
; CallFrame loads known values into r10, r11, xmm4, xmm5, the upper half of ymm4 (with AVX) and sets CF, then calls
; Frame(1, 2.0, 3, 4.0, 5). A detour that does not restore them shows as a "frame mismatch reg" line (main.cpp).
EXTERN g_probe:BYTE
EXTERN FrameBody:PROC

.data
c_xmm4    dq 0123456789ABCDEFh
c_xmm5    dq 0FEDCBA987654321h
c_hi   dq 0AAAABBBBCCCCDDDDh, 0EEEEFFFF00001111h
two   dq 4000000000000000h
four  dq 4010000000000000h

.code
SeFrame PROC
    setc byte ptr [g_probe+48]
    mov qword ptr [g_probe], r10
    mov qword ptr [g_probe+8], r11
    movsd qword ptr [g_probe+16], xmm4
    movsd qword ptr [g_probe+24], xmm5
    cmp byte ptr [g_probe+49], 0
    je noavx
    vextractf128 xmmword ptr [g_probe+32], ymm4, 1
noavx:
    jmp FrameBody
SeFrame ENDP

CallFrame PROC
    sub rsp, 38h
    mov r10, 1111222233334444h
    mov r11, 5555666677778888h
    movsd xmm4, qword ptr [c_xmm4]
    movsd xmm5, qword ptr [c_xmm5]
    cmp byte ptr [g_probe+49], 0
    je noavx2
    vinsertf128 ymm4, ymm4, xmmword ptr [c_hi], 1
noavx2:
    mov ecx, 1
    movsd xmm1, qword ptr [two]
    mov r8d, 3
    movsd xmm3, qword ptr [four]
    mov dword ptr [rsp+20h], 5
    stc
    call SeFrame
    add rsp, 38h
    ret
CallFrame ENDP
END
