all: hidraw usbvend

hidraw:
	$(CC) -Wall -Wextra -O2 -ggdb -l hidapi-hidraw hidraw2ser.c -o hidraw2ser.exe

usbvend:
	$(CC) -Wall -Wextra -O2 -ggdb -l usb-1.0 usbvend2ser.c -o usbvend2ser.exe
