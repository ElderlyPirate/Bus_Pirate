; AN1157 Table A-1 / P24QP serial loader, PIC24FJ64GA002.
; Copyright 2009 Mikael Gustafsson (inherited board entry/RTSP sequences).
; Copyright 2026 Bus Pirate contributors (new P24QP implementation).
; SPDX-License-Identifier: GPL-3.0-or-later AND Apache-2.0
; See COPYING.txt and ../NOTICE. No ds30 transport or legacy entry exists.
        .include "p24FJ64GA002.inc"
        .global __reset, __resetPRI, __resetALT, __DefaultInterrupt, loader_end
        .equ BOOT, 0xA800
        .equ APP, 0xA7FC
        .equ PTR, W2
        .equ COUNT, W3
        .equ ADDRESS, W4
        .equ SAVEADDR, W5
        .equ HISTORY, W7
        .equ RESIDENT, W8
        .equ PENDING, W9
        .equ TXSUM, W12
        .equ RXSUM, W13
        .equ TEMP, W14
        .bss
packet: .space 262
vector: .space 8
valid:  .space 2
        .section .entry_flags,bss,address(0x27FA)
flag:   .space 2
sig:    .space 4
        .section .app_entry,code,address(APP)
        .pword 0xFFFFFF,0xFFFFFF
        .section .version,code,address(0xABFA)
        .pword 0x0500
        .section .loader,code,address(BOOT)
__reset:
__resetPRI:
__resetALT:
        mov #__SP_init,W15
        mov #__SPLIM_init,W0
        mov W0,SPLIM
        nop
        clr RESIDENT
        setm HISTORY
        clr valid
        clr TBLPAG
        clr CLKDIV
        bclr OSCCON,#SOSCEN
pll:    btss OSCCON,#LOCK
        bra pll
        setm W0
        mov W0,AD1PCFG
        mov sig,W0
        mov #0x5926,W1
        cp W0,W1
        bra nz,strap
        mov sig+2,W0
        mov #0x3141,W1
        cp W0,W1
        bra nz,strap
        mov flag,RESIDENT
strap:  mov #flag,W0
        clr [W0]
        bclr LATB,#0
        bclr TRISB,#0
        bset TRISB,#1
        bset CNPU1,#CN5PUE
        repeat #31
        nop
        cp0 RESIDENT
        bra nz,uart
        btss PORTB,#1
        bra uart
        bra quit
uart:   mov #5,W0
        mov W0,RPINR18
        mov #3,W0
        mov W0,RPOR2
        bset LATA,#1
        bclr TRISA,#1
        mov #0x8008,W0
        mov W0,U1MODE
        mov #0x400,W0
        mov W0,U1STA
        mov #0x22,W0
        mov W0,U1BRG
sync:   rcall Receive
        mov #0x55,W1
        cp W0,W1
        bra nz,sync
sync2:  rcall Receive
        mov #0x55,W1
        cp W0,W1
        bra nz,sync
        mov #packet,PTR
        clr COUNT
        clr RXSUM
        clr W6
frame:  rcall Receive
        cp W0,#4
        bra z,endframe
        cp W0,#5
        bra z,escaped
        mov #0x55,W1
        cp W0,W1
        bra nz,decoded
        setm HISTORY
        bra sync2
escaped:rcall Receive
decoded:add.b W0,RXSUM,RXSUM
        cp0 W6
        bra z,first
        mov #261,W1
        cp COUNT,W1
        bra geu,bad
        mov.b PENDING,[PTR++]
        inc COUNT,COUNT
first:  mov W0,PENDING
        mov #1,W6
        bra frame
endframe:
        mov HISTORY,W10
        cp0 W6
        bra z,bad
        cp0.b RXSUM
        bra nz,bad
        cp0 COUNT
        bra nz,dispatch
        inc HISTORY,W0
        bra z,bad
        cp0 HISTORY
        bra z,versionreply
        cp HISTORY,#8
        bra z,finalize
        bra address
dispatch:
        mov #packet,PTR
        ze [PTR],W6
        cp COUNT,#2
        bra nz,normal
        cp0 W6
        bra nz,bad
        mov.b [PTR+1],W0
        cp0.b W0
        bra z,reset
        mov.b [PTR+1],W0
        cp.b W0,#2
        bra nz,bad
        clr HISTORY
versionreply:
        rcall Start
        clr W0
        rcall Send
        mov #2,W0
        rcall Send
        clr W0
        rcall Send
        mov #5,W0
        rcall Send
        bra Finish
normal: cp W6,#8
        bra nz,notfinal
        cp COUNT,#1
        bra nz,bad
        bra finalize
notfinal:
        cp COUNT,#1
        bra nz,full
        cp W6,HISTORY
        bra nz,bad
        bra address
full:   mov #5,W0
        cp COUNT,W0
        bra ltu,bad
        mov W6,HISTORY
address:
        mov #packet,PTR
        mov.b [PTR+4],W0
        ze W0,W0
        mov W0,TBLPAG
        mov.b [PTR+3],W0
        ze W0,W0
        sl W0,#8,ADDRESS
        mov.b [PTR+2],W0
        ze W0,W0
        ior ADDRESS,W0,ADDRESS
        mov ADDRESS,SAVEADDR
        mov.b [PTR+1],W1
        ze W1,W1
        cp0 W1
        bra z,bad
        cp HISTORY,#1
        bra z,read
        mov TBLPAG,W0
        cp0 W0
        bra nz,bad
        mov #0xA800,W0
        cp ADDRESS,W0
        bra geu,bad
        cp HISTORY,#2
        bra z,write
        cp HISTORY,#3
        bra nz,bad
        cp COUNT,#5
        bra z,eraseheader
        cp COUNT,#1
        bra gtu,bad
eraseheader:
        mov #0x3FF,W0
        and ADDRESS,W0,W0
        bra nz,bad
        mov #0xA800,W0
        sub W0,ADDRESS,W0
        lsr W0,#10,W0
        cp W1,W0
        bra gtu,bad
        mov W1,COUNT
        clr W10
        cp W1,W0
        bra nz,erase
        ; Invalidate an included app entry before erasing earlier app pages.
        mov #0xA400,W6
        tblwtl W6,[W6]
        mov #0x4042,W0
        rcall Commit
        inc W10,W10
        dec COUNT,COUNT
        bra z,erased_all
erase:  tblwtl ADDRESS,[ADDRESS]
        mov #0x4042,W0
        rcall Commit
        cp0 ADDRESS
        bra nz,erased
        rcall RestoreReset
erased:
        mov #0x400,W0
        add ADDRESS,W0,ADDRESS
        dec COUNT,COUNT
        bra nz,erase
erased_all:
        cp0 W10
        bra z,erase_done
        mov #BOOT,ADDRESS
erase_done:
        clr valid
        bra ack
read:   cp COUNT,#5
        bra z,readheader
        cp COUNT,#1
        bra gtu,bad
readheader:
        mov #64,W0
        cp W1,W0
        bra gtu,bad
        btst ADDRESS,#0
        bra nz,bad
        mov TBLPAG,W0
        cp0 W0
        bra nz,idread
        sl W1,#1,W0
        add ADDRESS,W0,W0
        bra c,bad
        mov #0xAC00,W6
        cp W0,W6
        bra gtu,bad
        bra readok
idread: mov #0xFF,W6
        cp W0,W6
        bra nz,bad
        cp ADDRESS,#2
        bra gtu,bad
        sl W1,#1,W0
        add ADDRESS,W0,W0
        cp W0,#4
        bra gtu,bad
readok: mov W1,COUNT
        rcall Start
        mov #5,W6
head:   ze [PTR++],W0
        rcall Send
        dec W6,W6
        bra nz,head
readword:
        tblrdl [ADDRESS],W1
        mov W1,W0
        rcall Send
        lsr W1,#8,W0
        rcall Send
        tblrdh [ADDRESS],W0
        rcall Send
        clr W0
        rcall Send
        inc2 ADDRESS,ADDRESS
        dec COUNT,COUNT
        bra nz,readword
        rcall SaveAddress
        bra Finish
write:  cp W1,#1
        bra nz,bad
        mov #0x7F,W0
        and ADDRESS,W0,W0
        bra nz,bad
        mov #261,W0
        cp COUNT,W0
        bra z,havewrite
        cp COUNT,#1
        bra leu,cached
        cp COUNT,#5
        bra nz,bad
cached: cp W10,#2
        bra nz,bad
        ; Repeat/replicate only a preceding successful write.
havewrite:
        cp0 ADDRESS
        bra nz,notzero
        mov #packet+5,PTR
        mov.b [PTR+2],W0
        cp.b W0,#4
        bra nz,bad
        mov.b [PTR+1],W0
        ze W0,W0
        sl W0,#8,W0
        ze [PTR],W1
        ior W0,W1,W0
        btst W0,#0
        bra nz,bad
        mov #0x200,W1
        cp W0,W1
        bra ltu,bad
        mov #APP,W1
        cp W0,W1
        bra geu,bad
        add #3,PTR
        mov #5,W6
vcheck: cp0.b [PTR++]
        bra nz,bad
        dec W6,W6
        bra nz,vcheck
        mov #packet+5,PTR
        mov #vector,W1
        repeat #7
        mov.b [PTR++],[W1++]
        mov #1,W0
        mov W0,valid
        mov #packet+5,PTR
        mov #0xA800,W0
        mov.b W0,[PTR++]
        swap W0
        mov.b W0,[PTR++]
        mov #4,W0
        mov.b W0,[PTR++]
        clr.b [PTR++]
        repeat #3
        clr.b [PTR++]
notzero:mov #0xA780,W0
        cp ADDRESS,W0
        bra nz,load
        mov #packet+253,PTR
        mov #0xFF,W0
        mov #2,W6
blankvec:
        mov.b W0,[PTR++]
        mov.b W0,[PTR++]
        mov.b W0,[PTR++]
        clr.b [PTR++]
        dec W6,W6
        bra nz,blankvec
load:   mov #packet+5,PTR
        mov #64,COUNT
latches:
        cp ADDRESS,#4
        bra geu,loadword
        setm W0
        tblwtl W0,[ADDRESS]
        tblwth W0,[ADDRESS]
        add #3,PTR
        bra phantom
loadword:
        tblwtl.b [PTR++],[ADDRESS++]
        tblwtl.b [PTR++],[ADDRESS--]
        tblwth.b [PTR++],[ADDRESS]
phantom:
        cp0.b [PTR++]
        bra nz,bad
        inc2 ADDRESS,ADDRESS
        dec COUNT,COUNT
        bra nz,latches
        mov #0x4001,W0
        rcall Commit
        mov #packet+5,PTR
        mov #64,COUNT
verify: tblrdl [SAVEADDR],W0
        cp.b W0,[PTR++]
        bra nz,bad
        swap W0
        cp.b W0,[PTR++]
        bra nz,bad
        tblrdh.b [SAVEADDR],W0
        cp.b W0,[PTR++]
        bra nz,bad
        inc PTR,PTR
        inc2 SAVEADDR,SAVEADDR
        dec COUNT,COUNT
        bra nz,verify
        cp HISTORY,#8
        bra nz,restorecache
        mov #2,W0
        mov W0,valid
        bra ack
restorecache:
        mov #0x80,W0
        cp SAVEADDR,W0
        bra nz,ack
        mov #vector,PTR
        mov #packet+5,W1
        repeat #7
        mov.b [PTR++],[W1++]
ack:    rcall SaveAddress
        rcall Start
        mov HISTORY,W0
        rcall Send
        bra Finish
finalize:
        mov valid,W0
        cp0 W0
        bra z,bad
        cp W0,#2
        bra z,finalack
        clr TBLPAG
        ; Commit the continuation first; the entry stays erased until last.
        mov #vector+4,PTR
        mov #APP+2,ADDRESS
        mov #2,COUNT
vload:  tblwtl.b [PTR++],[ADDRESS++]
        tblwtl.b [PTR++],[ADDRESS--]
        tblwth.b [PTR++],[ADDRESS]
        inc PTR,PTR
        mov #0x4003,W0
        rcall Commit
        mov #vector,PTR
        mov #APP,ADDRESS
        dec COUNT,COUNT
        bra nz,vload
        mov #APP,SAVEADDR
        mov #vector,PTR
        mov #2,COUNT
        mov #8,HISTORY
        bra verify
finalack:
        mov #8,HISTORY
        bra ack
SaveAddress:
        mov #packet+2,PTR
        mov.b ADDRESS,[PTR++]
        lsr ADDRESS,#8,W0
        mov.b W0,[PTR]
        return
bad:    mov #__SP_init,W15
        setm HISTORY
        clr valid
        rcall Start
        mov #0xFF,W0
        rcall Send
Finish: neg.b TXSUM,W0
        rcall Send
        mov #4,W0
        rcall Raw
        bra sync
Start:  clr TXSUM
        mov #0x55,W0
        rcall Raw
        bra Raw
Send:   add.b W0,TXSUM,TXSUM
        mov #0x55,TEMP
        cp.b W0,TEMP
        bra z,quote
        cp.b W0,#4
        bra z,quote
        cp.b W0,#5
        bra nz,Raw
quote:  mov W0,TEMP
        mov #5,W0
        rcall Raw
        mov TEMP,W0
Raw:    btsc U1STA,#UTXBF
        bra Raw
        mov W0,U1TXREG
        return
RestoreReset:
        clr W6
        mov #BOOT,W0
        tblwtl W0,[W6]
        mov #4,W0
        tblwth W0,[W6]
        mov #0x4003,W0
        rcall Commit
        mov #2,W6
        clr W0
        tblwtl W0,[W6]
        tblwth W0,[W6]
        mov #0x4003,W0
        bra Commit
Commit: mov W0,NVMCON
        disi #5
        mov #0x55,W0
        mov W0,NVMKEY
        mov #0xAA,W0
        mov W0,NVMKEY
        bset NVMCON,#WR
        nop
        nop
nvmbusy:btsc NVMCON,#WR
        bra nvmbusy
        bclr NVMCON,#WREN
        btsc NVMCON,#WRERR
        bra bad
        return
Receive:
        mov #17,W10
outer:  clr W11
poll:   btsc U1STA,#OERR
        bra rxerror
        btss U1STA,#URXDA
        bra empty
        mov U1STA,W0
        and #0xC,W0
        bra nz,rxerror
        mov U1RXREG,W0
        and #0xFF,W0
        return
empty:  dec W11,W11
        bra nz,poll
        dec W10,W10
        bra nz,outer
rxerror:
        mov #__SP_init,W15
        bclr U1STA,#OERR
flushrx:btss U1STA,#URXDA
        bra flushed
        mov U1RXREG,W0
        bra flushrx
flushed:
        setm HISTORY
        clr valid
        cp0 RESIDENT
        bra nz,sync
        btss PORTB,#1
        bra sync
quit:   clr TBLPAG
        mov #APP,W0
        tblrdl [W0],W1
        inc W1,W1
        bra nz,appgood
        tblrdh [W0],W1
        mov #0xFF,W6
        cp.b W1,W6
        bra z,uart
appgood:bclr U1MODE,#UARTEN
        bclr LATA,#1
        bset TRISA,#1
        bclr CNPU1,#CN5PUE
        bset TRISB,#0
        bra APP
reset:  reset
__DefaultInterrupt:
        reset
loader_end:
        .end
