"""Original diagnostic presentation for the K10 controller fixtures."""
import struct

# Authored 5x7 uppercase glyphs (one bit per pixel).
FONT = {
    'A':(14,17,17,31,17,17,17),'B':(30,17,17,30,17,17,30),
    'C':(14,17,16,16,16,17,14),'D':(30,17,17,17,17,17,30),
    'E':(31,16,16,30,16,16,31),'G':(14,17,16,23,17,17,14),
    'I':(14,4,4,4,4,4,14),'N':(17,25,21,19,17,17,17),
    'O':(14,17,17,17,17,17,14),'P':(30,17,17,30,16,16,16),
    'R':(30,17,17,30,20,18,17),'S':(15,16,16,14,1,1,30),
    'T':(31,4,4,4,4,4,4),'U':(17,17,17,17,17,17,14),
    'W':(17,17,17,21,21,21,10),'Y':(17,17,10,4,4,4,4),
    ' ':(0,)*7,
}


def lines(platform, pressed):
    return (platform.upper() + ' RA PROBE', 'PRESS A',
            'INPUT RECORDED' if pressed else 'AWAITING INPUT')


def gb_screen(rom, platform):
    letters = ''.join(FONT)
    for i, char in enumerate(letters):
        data = bytes(v for row in (*FONT[char], 0) for v in (row << 1, row << 1))
        rom[0x1000 + i*16:0x1010 + i*16] = data
    for base, pressed in ((0x2000, False), (0x2400, True)):
        rom[base:base+1024] = bytes([letters.index(' ')])*1024
        for y, text in zip((3, 7, 11), lines(platform, pressed)):
            at = base + y*32 + (20-len(text))//2
            rom[at:at+len(text)] = bytes(letters.index(c) for c in text)

    end = rom.index(bytes.fromhex('18fe'), 0x150)
    assert end + 3 < 0x300
    rom[end:end+3] = bytes.fromhex('c30003')
    # Draw the ready screen, wait for A, present input feedback, set marker.
    main = bytes.fromhex('210020cd40033e10e000f000f000e60120f8210024cd40033e01ea05c018fe')
    rom[0x300:0x300+len(main)] = main
    # Preserve source map in HL across LCD setup and common tile copy.
    draw = bytes.fromhex(
        'e5f040cb7f2806f044fe9038faafe040'
        '21001011008001' + struct.pack('<H', len(letters)*16).hex() + 'cda003'
        'e1110098010004cda0033ee4e0473e80e068'
        '3effe0693e7fe0693e52e0693e4ae0693e29e0693e25e069afe069afe069'
        '3e91e040c9')
    assert len(draw) <= 96
    rom[0x340:0x340+len(draw)] = draw
    rom[0x3a0:0x3aa] = bytes.fromhex('2a12130b78b120f8c900')


def gba_screen(rom):
    rom.extend(bytes(0x40000 - len(rom)))
    for base, pressed in ((0x10000, False), (0x23000, True)):
        bg = 0x1942 if pressed else 0x3023
        pixels = [bg] * (240*160)
        for y, text in zip((28, 69, 109), lines('gba', pressed)):
            x = (240-len(text)*12)//2
            for i, c in enumerate(text):
                for yy, row in enumerate(FONT[c]):
                    for xx in range(5):
                        if row & (16 >> xx):
                            px, py = x + i*12 + xx*2, y + yy*2
                            for dy in range(2):
                                at = (py+dy)*240+px
                                pixels[at:at+2] = [0x7fff]*2
        struct.pack_into('<38400H', rom, base, *pixels)
    struct.pack_into('<I', rom, 0xfc, 0xea0000bf)
    # ARM DMA3 configured once for each screen. Pixels are copied from ROM.
    ops = []
    literals = []
    def literal(reg, val):
        literals.append((len(ops), reg, val))
        ops.append(0)
    def dma(source):
        literal(0, 0x040000d4)
        literal(1, source)
        literal(2, 0x06000000)
        literal(3, 0x84004b00)
        ops.append(0xe880000e)  # stmia r0,{r1,r2,r3}
    literal(0, 0x04000000)
    literal(1, 0x403)
    ops.append(0xe5801000)
    dma(0x08010000)
    literal(0, 0x04000130)
    ops.extend((0xe1d010b0, 0xe3110001, 0x1afffffc))
    dma(0x08023000)
    literal(0, 0x03000004)
    ops.extend((0xe3a01001, 0xe5c01000, 0xeafffffe))
    for at, reg, val in literals:
        ops[at] = 0xe59f0000 | reg << 12 | (len(ops)-at-2)*4
        ops.append(val)
    struct.pack_into('<'+'I'*len(ops), rom, 0x400, *ops)
