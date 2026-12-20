; Kenshi.Cheats.dll: one stub per KenshiLib function the cheats call, jumping through its slot (filled with
; base + K_FUNCS[i].rva by kc_init). stubnames.h maps each mangled name to its stub with /ALTERNATENAME.

_DATA SEGMENT
PUBLIC kt_slots
kt_slots DQ 81 DUP(0)
_DATA ENDS

_TEXT SEGMENT
PUBLIC kt_f0
kt_f0 PROC
    jmp qword ptr [kt_slots + 0]
kt_f0 ENDP
PUBLIC kt_f1
kt_f1 PROC
    jmp qword ptr [kt_slots + 8]
kt_f1 ENDP
PUBLIC kt_f2
kt_f2 PROC
    jmp qword ptr [kt_slots + 16]
kt_f2 ENDP
PUBLIC kt_f3
kt_f3 PROC
    jmp qword ptr [kt_slots + 24]
kt_f3 ENDP
PUBLIC kt_f4
kt_f4 PROC
    jmp qword ptr [kt_slots + 32]
kt_f4 ENDP
PUBLIC kt_f5
kt_f5 PROC
    jmp qword ptr [kt_slots + 40]
kt_f5 ENDP
PUBLIC kt_f6
kt_f6 PROC
    jmp qword ptr [kt_slots + 48]
kt_f6 ENDP
PUBLIC kt_f7
kt_f7 PROC
    jmp qword ptr [kt_slots + 56]
kt_f7 ENDP
PUBLIC kt_f8
kt_f8 PROC
    jmp qword ptr [kt_slots + 64]
kt_f8 ENDP
PUBLIC kt_f9
kt_f9 PROC
    jmp qword ptr [kt_slots + 72]
kt_f9 ENDP
PUBLIC kt_f10
kt_f10 PROC
    jmp qword ptr [kt_slots + 80]
kt_f10 ENDP
PUBLIC kt_f11
kt_f11 PROC
    jmp qword ptr [kt_slots + 88]
kt_f11 ENDP
PUBLIC kt_f12
kt_f12 PROC
    jmp qword ptr [kt_slots + 96]
kt_f12 ENDP
PUBLIC kt_f13
kt_f13 PROC
    jmp qword ptr [kt_slots + 104]
kt_f13 ENDP
PUBLIC kt_f14
kt_f14 PROC
    jmp qword ptr [kt_slots + 112]
kt_f14 ENDP
PUBLIC kt_f15
kt_f15 PROC
    jmp qword ptr [kt_slots + 120]
kt_f15 ENDP
PUBLIC kt_f16
kt_f16 PROC
    jmp qword ptr [kt_slots + 128]
kt_f16 ENDP
PUBLIC kt_f17
kt_f17 PROC
    jmp qword ptr [kt_slots + 136]
kt_f17 ENDP
PUBLIC kt_f18
kt_f18 PROC
    jmp qword ptr [kt_slots + 144]
kt_f18 ENDP
PUBLIC kt_f19
kt_f19 PROC
    jmp qword ptr [kt_slots + 152]
kt_f19 ENDP
PUBLIC kt_f20
kt_f20 PROC
    jmp qword ptr [kt_slots + 160]
kt_f20 ENDP
PUBLIC kt_f21
kt_f21 PROC
    jmp qword ptr [kt_slots + 168]
kt_f21 ENDP
PUBLIC kt_f22
kt_f22 PROC
    jmp qword ptr [kt_slots + 176]
kt_f22 ENDP
PUBLIC kt_f23
kt_f23 PROC
    jmp qword ptr [kt_slots + 184]
kt_f23 ENDP
PUBLIC kt_f24
kt_f24 PROC
    jmp qword ptr [kt_slots + 192]
kt_f24 ENDP
PUBLIC kt_f25
kt_f25 PROC
    jmp qword ptr [kt_slots + 200]
kt_f25 ENDP
PUBLIC kt_f26
kt_f26 PROC
    jmp qword ptr [kt_slots + 208]
kt_f26 ENDP
PUBLIC kt_f27
kt_f27 PROC
    jmp qword ptr [kt_slots + 216]
kt_f27 ENDP
PUBLIC kt_f28
kt_f28 PROC
    jmp qword ptr [kt_slots + 224]
kt_f28 ENDP
PUBLIC kt_f29
kt_f29 PROC
    jmp qword ptr [kt_slots + 232]
kt_f29 ENDP
PUBLIC kt_f30
kt_f30 PROC
    jmp qword ptr [kt_slots + 240]
kt_f30 ENDP
PUBLIC kt_f31
kt_f31 PROC
    jmp qword ptr [kt_slots + 248]
kt_f31 ENDP
PUBLIC kt_f32
kt_f32 PROC
    jmp qword ptr [kt_slots + 256]
kt_f32 ENDP
PUBLIC kt_f33
kt_f33 PROC
    jmp qword ptr [kt_slots + 264]
kt_f33 ENDP
PUBLIC kt_f34
kt_f34 PROC
    jmp qword ptr [kt_slots + 272]
kt_f34 ENDP
PUBLIC kt_f35
kt_f35 PROC
    jmp qword ptr [kt_slots + 280]
kt_f35 ENDP
PUBLIC kt_f36
kt_f36 PROC
    jmp qword ptr [kt_slots + 288]
kt_f36 ENDP
PUBLIC kt_f37
kt_f37 PROC
    jmp qword ptr [kt_slots + 296]
kt_f37 ENDP
PUBLIC kt_f38
kt_f38 PROC
    jmp qword ptr [kt_slots + 304]
kt_f38 ENDP
PUBLIC kt_f39
kt_f39 PROC
    jmp qword ptr [kt_slots + 312]
kt_f39 ENDP
PUBLIC kt_f40
kt_f40 PROC
    jmp qword ptr [kt_slots + 320]
kt_f40 ENDP
PUBLIC kt_f41
kt_f41 PROC
    jmp qword ptr [kt_slots + 328]
kt_f41 ENDP
PUBLIC kt_f42
kt_f42 PROC
    jmp qword ptr [kt_slots + 336]
kt_f42 ENDP
PUBLIC kt_f43
kt_f43 PROC
    jmp qword ptr [kt_slots + 344]
kt_f43 ENDP
PUBLIC kt_f44
kt_f44 PROC
    jmp qword ptr [kt_slots + 352]
kt_f44 ENDP
PUBLIC kt_f45
kt_f45 PROC
    jmp qword ptr [kt_slots + 360]
kt_f45 ENDP
PUBLIC kt_f46
kt_f46 PROC
    jmp qword ptr [kt_slots + 368]
kt_f46 ENDP
PUBLIC kt_f47
kt_f47 PROC
    jmp qword ptr [kt_slots + 376]
kt_f47 ENDP
PUBLIC kt_f48
kt_f48 PROC
    jmp qword ptr [kt_slots + 384]
kt_f48 ENDP
PUBLIC kt_f49
kt_f49 PROC
    jmp qword ptr [kt_slots + 392]
kt_f49 ENDP
PUBLIC kt_f50
kt_f50 PROC
    jmp qword ptr [kt_slots + 400]
kt_f50 ENDP
PUBLIC kt_f51
kt_f51 PROC
    jmp qword ptr [kt_slots + 408]
kt_f51 ENDP
PUBLIC kt_f52
kt_f52 PROC
    jmp qword ptr [kt_slots + 416]
kt_f52 ENDP
PUBLIC kt_f53
kt_f53 PROC
    jmp qword ptr [kt_slots + 424]
kt_f53 ENDP
PUBLIC kt_f54
kt_f54 PROC
    jmp qword ptr [kt_slots + 432]
kt_f54 ENDP
PUBLIC kt_f55
kt_f55 PROC
    jmp qword ptr [kt_slots + 440]
kt_f55 ENDP
PUBLIC kt_f56
kt_f56 PROC
    jmp qword ptr [kt_slots + 448]
kt_f56 ENDP
PUBLIC kt_f57
kt_f57 PROC
    jmp qword ptr [kt_slots + 456]
kt_f57 ENDP
PUBLIC kt_f58
kt_f58 PROC
    jmp qword ptr [kt_slots + 464]
kt_f58 ENDP
PUBLIC kt_f59
kt_f59 PROC
    jmp qword ptr [kt_slots + 472]
kt_f59 ENDP
PUBLIC kt_f60
kt_f60 PROC
    jmp qword ptr [kt_slots + 480]
kt_f60 ENDP
PUBLIC kt_f61
kt_f61 PROC
    jmp qword ptr [kt_slots + 488]
kt_f61 ENDP
PUBLIC kt_f62
kt_f62 PROC
    jmp qword ptr [kt_slots + 496]
kt_f62 ENDP
PUBLIC kt_f63
kt_f63 PROC
    jmp qword ptr [kt_slots + 504]
kt_f63 ENDP
PUBLIC kt_f64
kt_f64 PROC
    jmp qword ptr [kt_slots + 512]
kt_f64 ENDP
PUBLIC kt_f65
kt_f65 PROC
    jmp qword ptr [kt_slots + 520]
kt_f65 ENDP
PUBLIC kt_f66
kt_f66 PROC
    jmp qword ptr [kt_slots + 528]
kt_f66 ENDP
PUBLIC kt_f67
kt_f67 PROC
    jmp qword ptr [kt_slots + 536]
kt_f67 ENDP
PUBLIC kt_f68
kt_f68 PROC
    jmp qword ptr [kt_slots + 544]
kt_f68 ENDP
PUBLIC kt_f69
kt_f69 PROC
    jmp qword ptr [kt_slots + 552]
kt_f69 ENDP
PUBLIC kt_f70
kt_f70 PROC
    jmp qword ptr [kt_slots + 560]
kt_f70 ENDP
PUBLIC kt_f71
kt_f71 PROC
    jmp qword ptr [kt_slots + 568]
kt_f71 ENDP
PUBLIC kt_f72
kt_f72 PROC
    jmp qword ptr [kt_slots + 576]
kt_f72 ENDP
PUBLIC kt_f73
kt_f73 PROC
    jmp qword ptr [kt_slots + 584]
kt_f73 ENDP
PUBLIC kt_f74
kt_f74 PROC
    jmp qword ptr [kt_slots + 592]
kt_f74 ENDP
PUBLIC kt_f75
kt_f75 PROC
    jmp qword ptr [kt_slots + 600]
kt_f75 ENDP
PUBLIC kt_f76
kt_f76 PROC
    jmp qword ptr [kt_slots + 608]
kt_f76 ENDP
PUBLIC kt_f77
kt_f77 PROC
    jmp qword ptr [kt_slots + 616]
kt_f77 ENDP
PUBLIC kt_f78
kt_f78 PROC
    jmp qword ptr [kt_slots + 624]
kt_f78 ENDP
PUBLIC kt_f79
kt_f79 PROC
    jmp qword ptr [kt_slots + 632]
kt_f79 ENDP
PUBLIC kt_f80
kt_f80 PROC
    jmp qword ptr [kt_slots + 640]
kt_f80 ENDP
_TEXT ENDS
END
