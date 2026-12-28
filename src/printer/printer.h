/* printer.h - what printer.c and the save state, state.c, share. */
#ifndef PRINTER_H
#define PRINTER_H

#include "gb/gb_printer.h"

/* The status byte (M4). */
#define BAD_SUM      0x01u
#define BUSY         0x02u
#define FULL         0x04u /* the image has ended, not the memory */
#define UNPROCESSED  0x08u
#define PACKET_ERROR 0x10u

enum { INIT = 0x01, PRINT = 0x02, DATA = 0x04, BREAK = 0x08, POLL = 0x0F };

/* The bytes of a packet, by their place: two of sync, the command, the
 * compression, the length and then the payload, two of checksum and the two
 * of the answer. */
enum { SYNC_1, SYNC_2, COMMAND, COMPRESSION, LENGTH_LOW, LENGTH_HIGH, PAYLOAD };

#define TOO_LONG 0x400u /* of a payload */

/* What the job's next step ends. */
enum { NO_JOB, PREPARING, TURNING, SETTLING, PAUSING };

/* The printer's times, in clocks (M2, M6). */
#define BYTE_WAIT   21475u  /* 5.12 ms: timer TC4, 20 x 256 us */
#define TICK        42950u  /* 10.24 ms: timer TC2 */
#define IDLE_TICKS  13u     /* 123 to 133 ms */
#define PAUSE_TICKS 12u     /* between two copies: 8644 */
#define PREPARE     104858u /* 25 ms from a Print to busy */
#define SETTLE      58720u  /* 14 ms more than its turns in a job */

#endif /* PRINTER_H */
