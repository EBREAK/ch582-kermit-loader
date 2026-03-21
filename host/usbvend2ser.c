#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include <sys/select.h>
#include <libusb-1.0/libusb.h>

libusb_device_handle *usbdev_handle = NULL;
libusb_device *usbdev = NULL;
uint8_t ep_out = 0;
uint8_t ep_in = 0;

void usbdev_read(void)
{
	int ret;
	int rret;
	uint8_t buf[64];
	ret = libusb_bulk_transfer(usbdev_handle, ep_in, buf, sizeof(buf),
				   &rret, 1);
	if (ret == LIBUSB_ERROR_TIMEOUT) {
		return;
	}
	if (ret != 0) {
		fprintf(stderr, "LIBUSB BULK RECV FAIL: %s\n",
			libusb_error_name(ret));
		exit(EXIT_FAILURE);
	}
	int idx;
	idx = 0;
	while (idx < rret) {
		ret = write(STDOUT_FILENO, &buf[idx], rret - idx);
		if (ret < 0) {
			perror("STDOUT WRITE FAIL");
			exit(EXIT_FAILURE);
		}
		idx += ret;
	}
}

void stdin_read(void)
{
	int ret;
	uint8_t buf[64];
	ret = read(STDIN_FILENO, buf, sizeof(buf));
	if (ret == 0) {
		exit(EXIT_SUCCESS);
	}
	if (ret < 0) {
		perror("STDIN READ");
		exit(EXIT_FAILURE);
	}
	int len;
	len = ret;
	int wret;
	ret = libusb_bulk_transfer(usbdev_handle, ep_out, buf, len, &wret,
				   1000);
	if (ret == LIBUSB_ERROR_TIMEOUT) {
		return;
	}
	if (ret != 0) {
		fprintf(stderr, "LIBUSB BULK SEND FAIL: %s\n",
			libusb_error_name(ret));
		exit(EXIT_FAILURE);
	}
}

void main_loop(void)
{
	fd_set rfds;
	struct timeval tv;
	int ret;
	while (1) {
		usbdev_read();
		FD_ZERO(&rfds);
		FD_SET(STDIN_FILENO, &rfds);
		memset(&tv, 0, sizeof(tv));
		tv.tv_sec = 0;
		tv.tv_usec = 1 * 1000;
		ret = select(128, &rfds, NULL, NULL, &tv);
		if (ret == 0) {
			continue;
		}
		if (ret < 0) {
			perror("SELECT FAIL");
			exit(EXIT_FAILURE);
		}
		if (FD_ISSET(STDIN_FILENO, &rfds)) {
			stdin_read();
		}
	}
}

int main(void)
{
	if (libusb_init(NULL) < 0) {
		fprintf(stderr, "LIBUSB INIT FAIL\n");
		exit(EXIT_FAILURE);
	}
	usbdev_handle = libusb_open_device_with_vid_pid(NULL, 0x1234, 0x5678);
	if (usbdev_handle == NULL) {
		fprintf(stderr, "LIBUSB DEVICE OPEN FAIL\n");
		exit(EXIT_FAILURE);
	}
	usbdev = libusb_get_device(usbdev_handle);
	if (usbdev == NULL) {
		fprintf(stderr, "LIBUSB DEVICE GET DEVICE FAIL\n");
		exit(EXIT_FAILURE);
	}
	struct libusb_config_descriptor *config;
	if (libusb_get_config_descriptor(usbdev, 0, &config) < 0) {
		fprintf(stderr, "LIBUSB GET CONFIG DESC FAIL\n");
		exit(EXIT_FAILURE);
	}
	assert(config->bNumInterfaces > 0);
	const struct libusb_interface *iface = NULL;
	int ifi, epi;
	for (ifi = 0; ifi < config->bNumInterfaces; ifi++) {
		if ((config->interface[ifi].altsetting[0].bInterfaceClass ==
		     0xFF) &&
		    (config->interface[ifi].altsetting[0].bInterfaceSubClass ==
		     0xFF) &&
		    (config->interface[ifi].altsetting[0].bInterfaceProtocol ==
		     0xFF) &&
		    (config->interface[ifi].altsetting[0].bNumEndpoints == 2)) {
			printf("INTERFACE %d\n", ifi);
			libusb_detach_kernel_driver(usbdev_handle, ifi);
			if (libusb_claim_interface(usbdev_handle, ifi) != 0) {
				fprintf(stderr,
					"LIBUSB CLAIM INTERFACE FAIL\n");
				exit(EXIT_FAILURE);
			}
			iface = &config->interface[ifi];
			for (epi = 0; epi < 2; epi++) {
				if ((iface->altsetting[0]
					     .endpoint[epi]
					     .bEndpointAddress &
				     LIBUSB_ENDPOINT_DIR_MASK) ==
				    LIBUSB_ENDPOINT_IN) {
					ep_in = iface->altsetting[0]
							.endpoint[epi]
							.bEndpointAddress;
					printf("EP IN 0x%02X\n", ep_in);
				}
				if ((iface->altsetting[0]
					     .endpoint[epi]
					     .bEndpointAddress &
				     LIBUSB_ENDPOINT_DIR_MASK) ==
				    LIBUSB_ENDPOINT_OUT) {
					ep_out = iface->altsetting[0]
							 .endpoint[epi]
							 .bEndpointAddress;
					printf("EP OUT 0x%02X\n", ep_out);
				}
			}
			break;
		}
	}

	if (iface == NULL) {
		fprintf(stderr, "INTERFACE NOT FOUND\n");
		exit(EXIT_FAILURE);
	}
	if (ep_in == 0) {
		fprintf(stderr, "EP IN NOT FOUND\n");
		exit(EXIT_FAILURE);
	}
	if (ep_out == 0) {
		fprintf(stderr, "EP OUT NOT FOUND\n");
		exit(EXIT_FAILURE);
	}
	main_loop();
}
