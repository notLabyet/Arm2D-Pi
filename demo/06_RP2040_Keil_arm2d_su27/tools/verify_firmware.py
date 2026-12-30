"""Check the default 250 MHz UF2 or both Keil outputs. --emulate runs ARM scene callbacks from UF2.

The simulation starts at the C runtime scatter loader, NOT at hardware reset.
No clock/IMU/LCD hardware is emulated. The dual-core test schedules two M0
contexts on shared SRAM at the job/complete SEV instructions.
"""
from pathlib import Path
import argparse
import struct
import sys
from elftools.elf.elffile import ELFFile

ROOT = Path(__file__).resolve().parents[1]
MDK = ROOT/'project'/'mdk'
FLASH, RAM, END = 0x10000000, 0x20000000, 0x20042000
sys.path.insert(0, str(ROOT/'tools'/'.emulator'))


def check(elf, path):
    uf2 = path.read_bytes()
    assert len(uf2) and len(uf2)%512 == 0
    data = bytearray()
    assert elf.header.e_machine == 'EM_ARM'
    for i in range(len(uf2)//512):
        h = struct.unpack_from('<8I',uf2,i*512)
        assert h == (0xa324655, 0x9e5d5157, 0x2000, FLASH+i*256,
                     256, i, len(uf2)//512, 0xe48bff56)
        assert struct.unpack_from('<I',uf2,i*512+508)[0] == 0x0ab16f30
        data.extend(uf2[i*512+32:i*512+288])
    assert len(data) <= 0x200000
    crc = 0xffffffff
    for b in data[:252]:
        crc ^= b<<24
        for _ in range(8):
            crc = ((crc<<1) ^ (0x04c11db7 if crc>>31 else 0)) & 0xffffffff
    assert struct.unpack_from('<I',data,252)[0] == crc
    sp, reset = struct.unpack_from('<II',data,256)
    assert RAM < sp < END and sp%8 == 0
    assert FLASH+256 < reset < FLASH+len(data) and reset&1
    limit = elf.get_section_by_name('SRAM_WATERMARK')['sh_addr']
    assert limit <= END
    last = 0
    for seg in elf.iter_segments():
        if seg['p_type'] != 'PT_LOAD' or not seg['p_filesz']:
            continue
        start = seg['p_paddr']-FLASH
        size = seg['p_filesz']
        assert start == last
        # elf2uf2 replaces the boot2 padding word with the RP2040 CRC.
        count = 252 if start == 0 else size
        assert data[start:start+count] == seg.data()[:count]
        last = start+size
    assert 0 <= len(data)-last < 256
    print(f'{path.name}: {len(uf2)//512} blocks, AXF match, boot2 CRC {crc:08X}, '
          f'entry {reset:#x}, free above SRAM watermark {END-limit:,} bytes')
    return bytes(data), sp, limit


def emulate(elf, rom, sp, limit, mhz, profile=False):
    import unicorn as u
    from unicorn.arm_const import (UC_ARM_REG_R0 as R0, UC_ARM_REG_R1 as R1,
        UC_ARM_REG_R2 as R2, UC_ARM_REG_R3 as R3, UC_ARM_REG_SP as SP,
        UC_ARM_REG_LR as LR, UC_ARM_REG_PC as PC, UC_CPU_ARM_CORTEX_M0)
    import numpy as np
    from PIL import Image
    syms = {s.name:s for s in elf.get_section_by_name('.symtab').iter_symbols() if s.name}
    def addr(k):
        return syms[k]['st_value']
    def sev(k):
        offset = addr(k)&~1
        code = cpu.mem_read(offset,syms[k]['st_size'])
        return offset+code.index(b'\x40\xbf')

    cpu = u.Uc(u.UC_ARCH_ARM, u.UC_MODE_THUMB | u.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M0)
    cpu.mem_map(FLASH, 0x200000)
    cpu.mem_write(FLASH,rom)
    cpu.mem_protect(FLASH,0x200000,u.UC_PROT_READ|u.UC_PROT_EXEC)
    cpu.mem_map(RAM, END-RAM)
    cpu.mem_map(0x40054000,4096)  # time_us_32 while waiting for the other core
    # The two ARM contexts run complete strips between handoffs, so no
    # outstanding hardware division spans a context switch.
    sio = 0xd0000000
    cpu.mem_map(sio,4096)
    cpu.mem_write(sio+0x78,struct.pack('<I',1))
    def divide(uc, access, address, size, divisor, user):
        dividend, = struct.unpack('<I',uc.mem_read(sio+0x60,4))
        assert divisor and size == 4
        uc.mem_write(sio+0x70,struct.pack('<I',dividend//divisor))
    cpu.hook_add(u.UC_HOOK_MEM_WRITE, divide, begin=sio+0x64,end=sio+0x67)
    stop = FLASH+0x1ffff0
    # Use the linked Arm-2D pool, including when less than one extra PFB
    # remains above SRAM_WATERMARK. The final strip ends at the pool end.
    pool = syms['__user_scene_player_init.s_tPFBs']
    assert pool['st_size'] >= 3*480*16
    dst = pool['st_value']+pool['st_size']-480*16
    roi, loader = END-0x100, END-0x200
    assert loader >= limit
    for table in ('tris','model','palette','sky_ramp','sea_ramp','wave_lut','land_256','land_64'):
        assert RAM <= addr(table) < limit
    assert RAM <= addr('flight_bootsel_pressed') < limit
    if mhz == 250: assert RAM <= addr('worker') < limit
    reg, put = cpu.reg_read, cpu.reg_write
    def run(start, until):
        try:
            cpu.emu_start(start|1,until&~1,timeout=15_000_000,count=30_000_000)
        except u.UcError:
            print(f'M0 error at {reg(PC):#x}, LR {reg(LR):#x}, SP {reg(SP):#x}')
            raise
        assert reg(PC) == until&~1, (hex(reg(PC)),hex(until))
    put(SP,sp)
    run(addr('__main'),addr('__rt_entry'))  # actual Keil scatter initialization
    tables = elf.get_section_by_name('ER_FLIGHT_TABLES')
    assert cpu.mem_read(tables['sh_addr'],tables['sh_size']) == tables.data()
    cpu.mem_write(addr('PERFC')+24, struct.pack('<I', mhz*1000))
    def clock(uc, address, size, user):
        put(R0, (ms*mhz*1000)&0xffffffff)
        put(R1, (ms*mhz*1000)>>32)
        put(PC, reg(LR))
    tick = addr('get_system_ticks')&~1
    cpu.hook_add(u.UC_HOOK_CODE,clock,begin=tick,end=tick)
    def call(*args):
        put(SP,sp-8)
        put(LR,stop|1)
        for register,arg in zip([R0,R1,R2,R3],args):
            put(register,arg)

    # Test the BOOTSEL routine against synthetic register values. This is
    # a check on the linked SRAM code and guard conditions, not pad timing.
    from unicorn.arm_const import UC_ARM_REG_PRIMASK
    dual = mhz == 250
    assert cpu.mem_read(addr('s_requested'),1)==b'\xc8'
    assert cpu.mem_read(addr('s_orientation'),1)==b'\xc8'
    ctrl,timer=0x4001800c,0x40054028
    cpu.mem_map(ctrl&~4095,4096)
    cpu.mem_write(ctrl,struct.pack('<I',0x102))
    writes=[]
    def advance_timer(uc,access,address,size,value,user):
        value=struct.unpack('<I',uc.mem_read(timer,4))[0]
        uc.mem_write(timer,struct.pack('<I',(value+1)&0xffffffff))
    def cs_write(uc,access,address,size,value,user):
        assert uc.reg_read(UC_ARM_REG_PRIMASK)==1
        writes.append(value)
    watch=cpu.hook_add(u.UC_HOOK_MEM_READ,advance_timer,begin=timer,end=timer+3)
    cpu.hook_add(u.UC_HOOK_MEM_WRITE,cs_write,begin=ctrl,end=ctrl+3)
    if dual:
        cpu.mem_write(addr('s_online'),b'\1')
        call()
        run(addr('flight_bootsel_pressed'),stop)
        assert not reg(R0) and not writes
        cpu.mem_write(addr('s_ready'),b'\1')
        cpu.mem_write(addr('s_job')+20,struct.pack('<I',1))
        call()
        run(addr('flight_bootsel_pressed'),stop)
        assert not reg(R0) and not writes
        cpu.mem_write(addr('s_job')+20,bytes(4))
    for pressed in (False,True):
        cpu.mem_write(sio+8,struct.pack('<I',0 if pressed else 2))
        cpu.mem_write(timer,struct.pack('<I',0xfffffffc))
        writes.clear()
        call()
        before=reg(UC_ARM_REG_PRIMASK)
        run(addr('flight_bootsel_pressed'),stop)
        assert reg(R0)==int(pressed) and writes==[0x2102,0x102]
        assert reg(UC_ARM_REG_PRIMASK)==before
    cpu.hook_del(watch)
    cpu.mem_write(timer,bytes(4))
    print('MADCTL direct; BOOTSEL SRAM, active-low, IRQ and chip-select restore OK')
    if dual:
        cpu.mem_write(addr('s_online'),b'\1')
        first, second = sev('__ThD_sim_draw'), sev('worker')
        saved = None
    ms=0
    call(addr('s_tSu27'))
    run(addr('__on_scene_su27_load'),stop)
    ref = np.asarray(Image.open(ROOT/'preview'/'reference.png'),dtype=np.uint16)
    ref = ((ref[:,:,0]>>3)<<11) | ((ref[:,:,1]>>2)<<5) | (ref[:,:,2]>>3)
    assert ref.shape == (8*240,5*240)
    if profile:
        # Count Thumb instructions in translated blocks. A proxy for work,
        # not cycle timing. Charge the slower half of each dual-core strip.
        from collections import Counter
        from bisect import bisect_right
        symbols=sorted((v['st_value']&~1,k) for k,v in syms.items()
                       if v['st_info']['type']=='STT_FUNC')
        starts=[v[0] for v in symbols]
        blocks={}
        calls=Counter()
        counts=Counter()
        total=0
        def count(uc,pc,size,_):
            calls[pc,size]+=1
        def sample():
            result=0
            for key,ncalls in calls.items():
                if key not in blocks:
                    pc,size=key
                    code=cpu.mem_read(pc,size)
                    j=instructions=0
                    while j<size:
                        j+=4 if code[j+1]>=0xe8 else 2
                        instructions+=1
                    blocks[key]=symbols[bisect_right(starts,pc)-1][1],instructions
                name,length=blocks[key]
                result+=ncalls*length
                counts[name]+=ncalls*length
            calls.clear()
            return result
        cpu.hook_add(u.UC_HOOK_BLOCK,count)
    for n in range(40):
        ms = n*200
        # Inject latched GP9 events and level into the real scene callback.
        if ms in (800,2000,3400):
            cpu.mem_write(addr('s_tPending'),bytes([1 if ms==2000 else 2]))
        if ms in (1400,2600):
            cpu.mem_write(addr('s_bFiring'),bytes([int(ms==1400)]))
        if profile: calls.clear()
        call(addr('s_tSu27'))
        run(addr('__on_scene_su27_frame_start'),stop)
        if profile:
            if ms not in (0,600,1800,3600,5000,7000):
                continue
            prep=sample()
            draw=0
        frame = bytearray()
        for y in range(0,240,16):
            cpu.mem_write(roi,struct.pack('<4h',0,y,240,16))
            call(loader,roi,dst,480)
            cpu.mem_write(reg(SP),struct.pack('<I',16))
            if dual:
                run(addr('__ThD_sim_draw'),first)
                if profile: main0=sample()
                main = cpu.context_save()
                if saved is None:
                    put(SP,addr('s_stack')+syms['s_stack']['st_size'])
                    run(addr('worker'),second)
                else:
                    cpu.context_restore(saved)
                    run(second+2,second)
                if profile: right=sample()
                saved = cpu.context_save()
                cpu.context_restore(main)
                run(first+2,stop)
                if profile: draw+=main0+max(sample(),right)
                assert cpu.mem_read(addr('s_online'),1) == b'\1'
            else:
                run(addr('__ThD_sim_draw'),stop)
                if profile: draw+=sample()
            assert not reg(R0)
            frame.extend(cpu.mem_read(dst,480*16))
        y,x = n//5*240,n%5*240
        actual = np.frombuffer(frame,'<u2').reshape(240,240)
        diff = np.count_nonzero(actual != ref[y:y+240,x:x+240])
        if diff:
            yy,xx=np.where(actual!=ref[y:y+240,x:x+240])
            print('Difference xy bounds:',xx.min(),yy.min(),xx.max(),yy.max())
            Image.fromarray(actual).save(ROOT/'build'/'actual.png')
            raise AssertionError((mhz,ms,diff))
        if profile:
            total+=prep+draw
            print(f'  {ms:4d} ms: prepare {prep}, dual draw {draw}, path {prep+draw}, RGB565 exact')
            continue
        print(f'  {mhz} MHz / {1+dual} ARM context(s): {ms} ms, 15 ROIs, RGB565 exact')


    if profile:
        print('Six frames, approximate Thumb instruction count on critical path:',total)
        print('Most instructions across both cores, by function:',counts.most_common(12))

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--emulate', action='store_true')
    parser.add_argument('--both',action='store_true')
    parser.add_argument('--profile',action='store_true',help='sample six frames and count Thumb instructions')
    args = parser.parse_args()
    for freq, folder in [(125,'Objects'),(250,'Objects250')]:
        if freq==125 and not args.both: continue
        name = 'su27_'+str(freq)
        with (MDK/folder/(name+'.axf')).open('rb') as src:
            elf = ELFFile(src)
            data, sp, end = check(elf, MDK/(name+'.uf2'))
            if args.emulate or args.profile:
                emulate(elf,data,sp,end,freq,args.profile)
