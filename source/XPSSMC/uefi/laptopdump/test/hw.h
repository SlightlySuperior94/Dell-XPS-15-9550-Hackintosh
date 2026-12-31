/* model hardware: one 8042, plain or MUX, Synaptics pads, a keyboard; virtual time in us */
void outb(u16,u8); u8 inb(u16); void outl(u16,u32); u32 inl(u16); void outw16(u16,u16); u16 inw16(u16); u64 tsc(void);
void rdmsr(u32,u32*,u32*); void cpuid(u32,u32,u32*);
