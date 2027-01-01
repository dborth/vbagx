/*
 * Game Boy Printer on the link port.
 *
 * A packet from the game is: 88 33, command, compression, length (2),
 * data, checksum (2), then two more bytes during which the printer answers
 * 0x81 and its status.  Everything in it is untrusted game data.
 */
#include <string.h>
#include "gbPrinter.h"

#define MAGIC_1 0x88
#define MAGIC_2 0x33

#define CMD_INIT 0x01
#define CMD_PRINT 0x02
#define CMD_DATA 0x04

#define STATUS_CHECKSUM 0x01
#define STATUS_PRINTING 0x02
#define STATUS_FULL 0x04
#define STATUS_UNPRINTED 0x08

#define DATA_MAX 0x2000 /* tile memory of the real printer */
#define PACKET_MAX 0x400
#define BAND_BYTES 0x280 /* two rows of 20 tiles */
#define BUSY_POLLS 3     /* packets answered "printing" after a print */

enum { S_MAGIC_1, S_MAGIC_2, S_HEADER, S_DATA, S_SUM_1, S_SUM_2, S_ALIVE, S_STATUS };

static int state;
static u8 command, compressed;
static int length, received;
static u16 sum, sentSum;
static u8 packet[PACKET_MAX];
static u8 header[4];

static u8 data[DATA_MAX];
static int dataCount;
static u8 status;
static int busy;

static u8 page[DATA_MAX * 4]; /* one shade per pixel */

void gbPrinterReset()
{
	state = S_MAGIC_1;
	received = 0;
	dataCount = 0;
	status = 0;
	busy = 0;
}

static void store(u8 b)
{
	if (dataCount < DATA_MAX)
		data[dataCount++] = b;
}

static void receiveData()
{
	if (!compressed) {
		for (int i = 0; i < length; i++)
			store(packet[i]);
		return;
	}
	for (int i = 0; i < length;) {
		u8 control = packet[i++];
		if (control & 0x80) { /* one byte, repeated */
			if (i >= length)
				break;
			for (int n = (control & 0x7f) + 2; n > 0; n--)
				store(packet[i]);
			i++;
		} else { /* bytes as they are */
			for (int n = control + 1; n > 0 && i < length; n--)
				store(packet[i++]);
		}
	}
}

static void print()
{
	/* the data is: sheets, margins, palette, exposure */
	if (length < 4)
		return;
	int sheets = packet[0];
	int margins = packet[1];
	u8 palette = packet[2] ? packet[2] : 0xe4;
	int height = dataCount / BAND_BYTES * 16;

	/* 2bpp tiles, 20 to a row, to one shade (0 white .. 3 black) per pixel */
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < GB_PRINTER_WIDTH; x++) {
			int at = (y / 8) * 20 * 16 + (x / 8) * 16 + (y % 8) * 2;
			int bit = 7 - x % 8;
			int color = ((data[at] >> bit) & 1) | (((data[at + 1] >> bit) & 1) << 1);
			page[y * GB_PRINTER_WIDTH + x] = (palette >> (color * 2)) & 3;
		}
	}

	/* no sheets is a paper feed only */
	systemGbPrint(page, sheets ? height : 0, margins);

	dataCount = 0;
	busy = BUSY_POLLS;
}

static void execute()
{
	if (sum != sentSum) {
		status |= STATUS_CHECKSUM;
		return;
	}
	status &= ~STATUS_CHECKSUM;

	switch (command) {
	case CMD_INIT:
		dataCount = 0;
		status = 0;
		busy = 0;
		return;
	case CMD_PRINT:
		print();
		break;
	case CMD_DATA:
		receiveData();
		break;
	}
}

static u8 currentStatus()
{
	u8 s = status;
	if (busy > 0) {
		busy--;
		s |= STATUS_PRINTING | STATUS_FULL;
	} else if (dataCount >= BAND_BYTES) {
		s |= STATUS_UNPRINTED;
	}
	return s;
}

u8 gbPrinterSend(u8 b)
{
	switch (state) {
	case S_MAGIC_1:
		if (b == MAGIC_1)
			state = S_MAGIC_2;
		return 0xff; /* outside a packet the line reads as unconnected */
	case S_MAGIC_2:
		if (b == MAGIC_2) {
			state = S_HEADER;
			received = 0;
			return 0;
		}
		state = b == MAGIC_1 ? S_MAGIC_2 : S_MAGIC_1;
		return 0xff;
	case S_HEADER:
		header[received++] = b;
		if (received == 4) {
			command = header[0];
			compressed = header[1] & 1;
			length = header[2] | (header[3] << 8);
			sum = header[0] + header[1] + header[2] + header[3];
			received = 0;
			if (length > PACKET_MAX)
				state = S_MAGIC_1; /* no game sends this: drop it */
			else
				state = length ? S_DATA : S_SUM_1;
		}
		return 0;
	case S_DATA:
		packet[received++] = b;
		sum += b;
		if (received == length)
			state = S_SUM_1;
		return 0;
	case S_SUM_1:
		sentSum = b;
		state = S_SUM_2;
		return 0;
	case S_SUM_2:
		sentSum |= b << 8;
		execute();
		state = S_ALIVE;
		return 0;
	case S_ALIVE:
		state = S_STATUS;
		return 0x81;
	case S_STATUS:
	default:
		state = S_MAGIC_1;
		return currentStatus();
	}
}
