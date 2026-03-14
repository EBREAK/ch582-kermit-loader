#include "CH58x_common.h"

void debug_putc(int c)
{
	UART1_SendString((uint8_t *)&c, 1);
}

void debug_puts(char *s)
{
	UART1_SendString((uint8_t *)s, strlen(s));
}

void debug_putnhex(int num, int width)
{
	const char num2hex_lut[] = "0123456789ABCDEF";
	while (width > 0) {
		debug_putc(num2hex_lut[(num >> ((width - 1) * 4)) & 0xF]);
		width -= 1;
	}
}
