#include <stdint.h>
#include "../vp9tiny.h"
#ifndef CLIP
#error define CLIP
#endif
__asm__(".section .rodata\n.balign 4\n.global clip\nclip:\n.incbin \"" CLIP
        "\"\n.global clip_end\nclip_end:\n.text\n");
extern const uint8_t clip[], clip_end[];
extern uint32_t _sbss, _ebss, _sdata, _edata, _sidata, _estack;

void *memset(void *d, int c, unsigned n)
{
    uint8_t *p = d;
    while (n--)
        *p++ = (uint8_t)c;
    return d;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    uint8_t *p = d;
    const uint8_t *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}

static void semi(uint32_t op, const void *arg)
{
    register uint32_t r0 __asm__("r0") = op;
    register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
}
static void putc_(char c)
{
    semi(3, &c);
}
static void puts_(const char *s)
{
    while (*s)
        putc_(*s++);
}
static void putu(uint32_t v)
{
    char b[11];
    int i = 10;
    b[i] = 0;
    do
    {
        b[--i] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    puts_(&b[i]);
}

static uint32_t reads, rbytes;
static void flash_read(void *ctx, uint32_t off, uint8_t *buf, uint32_t n)
{
    (void)ctx;
    uint32_t len = (uint32_t)(clip_end - clip);
    uint32_t k = off < len ? (len - off < n ? len - off : n) : 0;
    for (uint32_t i = 0; i < k; i++)
        buf[i] = clip[off + i];
    reads++;
    rbytes += k;
}
__attribute__((used)) void main_(void)
{
    vp9_dev dev = {0, flash_read};
    uint32_t len = (uint32_t)(clip_end - clip), off = 32;
    int i = 0;
    while (off + 12 <= len)
    {
        uint32_t sz =
            clip[off] | clip[off + 1] << 8 | clip[off + 2] << 16 | (uint32_t)clip[off + 3] << 24;
        vp9_header h;
        vp9_stats s;
        int e = vp9_parse_intra_frame(&dev, off + 12, sz, &h, &s);
        puts_("frame ");
        putu((uint32_t)i);
        puts_(": ");
        if (e)
        {
            puts_("err ");
            putu((uint32_t)e);
        }
        else
        {
            putu(h.w);
            puts_("x");
            putu(h.h);
            puts_(" blocks=");
            putu(s.blocks);
            puts_(" nzblk=");
            putu(s.nz_blocks);
            puts_(" eobsum=");
            putu(s.eob_sum);
            puts_(" tile=");
            putu(s.tile_bytes);
            puts_("B consumed=");
            putu(s.consumed);
            puts_("B over=");
            putu(s.over);
        }
        puts_("\n");
        off += 12 + sz;
        i++;
    }
    uint32_t bss_end = (uint32_t)&_ebss, top = (uint32_t)&_estack, p = bss_end;
    while (p < top && *(volatile uint32_t *)p == 0xDEADBEEFu)
        p += 4;
    uint32_t st = bss_end - 0x20000000u, stack = top - p;
    puts_("RAM: static=");
    putu(st);
    puts_("B stack high-water=");
    putu(stack);
    puts_("B TOTAL=");
    putu(st + stack);
    puts_("B / 10240B  flash reads=");
    putu(reads);
    puts_(" (");
    putu(rbytes);
    puts_("B) writes=0\n");
    semi(0x18, (const void *)0x20026);
    for (;;)
    {
    }
}
__attribute__((naked, noreturn)) void reset(void)
{
    __asm__ volatile(
        ".syntax unified\n ldr r0, =_ebss\n ldr r1, =0xDEADBEEF\n mov r2, sp\n subs r2, #64\n"
        "1: cmp r0, r2\n bhs 2f\n str r1, [r0]\n adds r0, #4\n b 1b\n"
        "2: ldr r0, =_sdata\n ldr r1, =_edata\n ldr r2, =_sidata\n"
        "3: cmp r0, r1\n bhs 4f\n ldr r3, [r2]\n str r3, [r0]\n adds r0, #4\n adds r2, #4\n b 3b\n"
        "4: ldr r0, =_sbss\n ldr r1, =_ebss\n movs r2, #0\n"
        "5: cmp r0, r1\n bhs 6f\n str r2, [r0]\n adds r0, #4\n b 5b\n"
        "6: bl main_\n");
}
