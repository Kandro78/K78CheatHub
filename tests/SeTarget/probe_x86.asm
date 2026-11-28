; Frame (the hooked function) records the registers it gets at entry into g_probe, then jumps to the C body.
; CallFrame loads known values into xmm0, xmm7, the upper half of ymm7 (with AVX) and sets CF, then calls
; Frame(1, 2.0, 3, 4.0, 5) (cdecl). A detour that does not restore them shows as a "frame mismatch reg" line (main.cpp).
.686
.xmm
.model flat, C
EXTERN g_probe:BYTE
EXTERN FrameBody:PROC

.data
c_xmm0    dq 0123456789ABCDEFh
c_xmm7    dq 0FEDCBA987654321h
c_hi   dq 0AAAABBBBCCCCDDDDh, 0EEEEFFFF00001111h

.code
SeFrame PROC
    setc byte ptr [g_probe+32]
    movsd qword ptr [g_probe], xmm0
    movsd qword ptr [g_probe+8], xmm7
    cmp byte ptr [g_probe+33], 0
    je noavx
    vextractf128 xmmword ptr [g_probe+16], ymm7, 1
noavx:
    jmp FrameBody
SeFrame ENDP

CallFrame PROC
    movsd xmm0, qword ptr [c_xmm0]
    movsd xmm7, qword ptr [c_xmm7]
    cmp byte ptr [g_probe+33], 0
    je noavx2
    vinsertf128 ymm7, ymm7, xmmword ptr [c_hi], 1
noavx2:
    push 5
    push 40100000h
    push 0
    push 3
    push 40000000h
    push 0
    push 1
    stc
    call SeFrame
    add esp, 28
    ret
CallFrame ENDP
END
