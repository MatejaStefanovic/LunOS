#ifndef __KERNEL_PIC_H
#define __KERNEL_PIC_H

#include <stdint.h>
#include <kernel/io.h>

#define PIC1_COMMAND 0x20
#define PIC1_DATA    0x21
#define PIC2_COMMAND 0xA0
#define PIC2_DATA    0xA1

#define ICW1_ICW4                   0x01    /* Indicates that ICW4 will be present */
#define ICW1_SINGLE                 0x02    /* Single (cascade) mode */
#define ICW1_INTERVAL4              0x04    /* Call address interval 4 (8) */
#define ICW1_LEVEL                  0x08    /* Level triggered (edge) mode */
#define ICW1_INIT                   0x10    /* Initialization - required! */

#define ICW3_MASTER_SLAVE_ON_IRQ2   0x04    /* Master: there is a slave PIC at IRQ2 (0000 0100) */
#define ICW3_SLAVE_CASCADE_IDENTITY 0x02    /* Slave: its cascade identity is 2 (0000 0010) */

#define ICW4_8086                   0x01    /* 8086/88 (MCS-80/85) mode */
#define ICW4_AUTO                   0x02    /* Auto (normal) EOI */
#define ICW4_BUF_SLAVE              0x08    /* Buffered mode/slave */
#define ICW4_BUF_MASTER             0x0C    /* Buffered mode/master */
#define ICW4_SFNM                   0x10    /* Special fully nested (not) */

// Where the PIC IRQs land after remapping, right after the 32 CPU exceptions
#define PIC1_VECTOR_OFFSET  0x20    // master IRQ 0-7  -> vectors 32-39
#define PIC2_VECTOR_OFFSET  0x28    // slave  IRQ 8-15 -> vectors 40-47

#define PIC_MASK_ALL        0xFF

void pic_remap(uint8_t offset1, uint8_t offset2); 
void disable_pic(void);

#endif
