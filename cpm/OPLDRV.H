#ifndef OPLDRV_H
#define OPLDRV_H

void opl_init(void);
void opl_silence(void);
void opl_write_a(unsigned char reg, unsigned char val);
void opl_write_b(unsigned char reg, unsigned char val);
void tick_delay_20ms(void);

#endif /* OPLDRV_H */

