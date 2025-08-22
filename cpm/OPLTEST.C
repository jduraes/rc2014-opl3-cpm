/* OPLTEST.C - Minimal CP/M test: play a tone on channel 0 using OPL3 bank A */
#include "OPLDRV.H"

/* Operator offset map for OPL channel -> operator base (modulator). */
static const unsigned char op_ofs[9] = { 0,1,2, 8,9,10, 16,17,18 };

static void opw(unsigned char ch, unsigned char carrier, unsigned char reg_base, unsigned char val)
{
    unsigned char ofs = op_ofs[ch] + (carrier ? 3 : 0);
    unsigned char reg = reg_base + ofs; /* OPL2-style bank A op addressing */
    opl_write_a(reg, val);
}

static void chw(unsigned char reg_base, unsigned char ch, unsigned char val)
{
    opl_write_a(reg_base + ch, val);
}

static void note_on_ch0(void)
{
    /* Simple 2-op voice: mute modulator, audible carrier, fast attack, slow release */
    unsigned char ch = 0;

    /* Multiple (0x20), KSR=0, multiple=1 for both ops */
    opw(ch, 0, 0x20, 0x01);
    opw(ch, 1, 0x20, 0x01);

    /* TL: modulator max atten (mute), carrier moderate volume */
    opw(ch, 0, 0x40, 0x3F);
    opw(ch, 1, 0x40, 0x10);

    /* Attack/Decay */
    opw(ch, 0, 0x60, 0xF2);
    opw(ch, 1, 0x60, 0xF2);

    /* Sustain/Release */
    opw(ch, 0, 0x80, 0xF2);
    opw(ch, 1, 0x80, 0xF2);

    /* Waveform = 0 (sine) */
    opw(ch, 0, 0xE0, 0x00);
    opw(ch, 1, 0xE0, 0x00);

    /* Feedback & connection: feedback=0, two-op series (CON=0) */
    chw(0xC0, ch, 0x00);

    /* F-Number and Block for ~A4 (440Hz) at block=4, fnum ~= 0x244 */
    chw(0xA0, ch, 0x44);            /* A0 low bits */
    chw(0xB0, ch, 0x32);            /* B0: keyon(1<<5)|block(4<<2)|fnum>>8(0x02) */
}

static void note_off_ch0(void)
{
    unsigned char ch = 0;
    /* Clear key-on bit, keep block & fnum hi bits */
    chw(0xB0, ch, 0x12); /* 0x32 without keyon bit */
}

int main(void)
{
    opl_init();

    /* Play a tone on CH0 for ~2 seconds */
    note_on_ch0();
    for (unsigned char i = 0; i < 100; ++i) {
        tick_delay_20ms();
    }
    note_off_ch0();

    /* Brief pause, then silence */
    for (unsigned char i = 0; i < 10; ++i) {
        tick_delay_20ms();
    }
    opl_silence();

    return 0;
}

