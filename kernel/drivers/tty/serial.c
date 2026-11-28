#include <kernel/serial.h>
#include <kernel/io.h>
#include <klib/string.h>

#define COM1_PORT           0x3F8

// Register offsets from the base port
#define UART_DATA           0   // THR (write) / RBR (read), divisor low byte when DLAB=1
#define UART_INT_ENABLE     1   // IER, divisor high byte when DLAB=1
#define UART_FIFO_CTRL      2   // FCR
#define UART_LINE_CTRL      3   // LCR
#define UART_MODEM_CTRL     4   // MCR
#define UART_LINE_STATUS    5   // LSR

#define UART_LCR_8N1        0x03    // 8 data bits, no parity, 1 stop bit
#define UART_LCR_DLAB       0x80    // offsets 0/1 become the baud divisor
#define UART_FCR_ENABLE     0xC7    // enable + clear both FIFOs, 14 byte threshold
#define UART_MCR_NORMAL     0x0F    // DTR, RTS, OUT1, OUT2
#define UART_MCR_LOOPBACK   0x1E    // loopback mode for the self test
#define UART_LSR_THR_EMPTY  0x20    // ready to take the next byte

#define UART_BAUD_DIVISOR   1       // 115200 / 1 = 115200 baud
#define UART_TEST_BYTE      0xAE

// False if there's no working UART 
// every write is then silently dropped instead of spinning forever
static bool serial_present = false;

bool serial_init(void){
    outb(COM1_PORT + UART_INT_ENABLE, 0x00);
    outb(COM1_PORT + UART_LINE_CTRL, UART_LCR_DLAB);
    outb(COM1_PORT + UART_DATA, UART_BAUD_DIVISOR & 0xFF);
    outb(COM1_PORT + UART_INT_ENABLE, (UART_BAUD_DIVISOR >> 8) & 0xFF);
    outb(COM1_PORT + UART_LINE_CTRL, UART_LCR_8N1);
    outb(COM1_PORT + UART_FIFO_CTRL, UART_FCR_ENABLE);

    // In loopback mode a sent byte comes straight back, if it doesn't there's no UART
    outb(COM1_PORT + UART_MODEM_CTRL, UART_MCR_LOOPBACK);
    outb(COM1_PORT + UART_DATA, UART_TEST_BYTE);
    if(inb(COM1_PORT + UART_DATA) != UART_TEST_BYTE)
        return false;

    outb(COM1_PORT + UART_MODEM_CTRL, UART_MCR_NORMAL);
    serial_present = true;
    return true;
}

void serial_putchar(char c){
    if(!serial_present)
        return;

    // Terminals expect \r\n, a bare \n only moves down a line
    if(c == '\n')
        serial_putchar('\r');

    while(!(inb(COM1_PORT + UART_LINE_STATUS) & UART_LSR_THR_EMPTY))
        __asm__ __volatile__("pause");

    outb(COM1_PORT + UART_DATA, (uint8_t)c);
}

void serial_write(const char *data, size_t size){
    for(size_t i = 0; i < size; i++)
        serial_putchar(data[i]);
}

void serial_writestring(const char *data){
    serial_write(data, strlen(data));
}
