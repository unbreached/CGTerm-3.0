#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include "gfx.h"
#include "menu.h"
#include "xfer.h"
#include "crc.h"
#include "timer.h"
#include "net.h"

#define XM_SOH 0x01
#define XM_STX 0x02
#define XM_EOT 0x04
#define XM_ACK 0x06
#define XM_NAK 0x15
#define XM_CAN 0x18
#define XM_PAD 0x1a
#define XM_C   0x43

#ifndef XMODEM_DEBUG
#define XMODEM_DEBUG 0
#endif

#if XMODEM_DEBUG
#define XMDBG(...) do { printf(__VA_ARGS__); fflush(stdout); } while (0)
#else
#define XMDBG(...) do { } while (0)
#endif

#if XMODEM_DEBUG
static const char *xm_name(int c) {
  switch (c) {
  case XM_SOH: return "SOH";
  case XM_STX: return "STX";
  case XM_EOT: return "EOT";
  case XM_ACK: return "ACK";
  case XM_NAK: return "NAK";
  case XM_CAN: return "CAN";
  case XM_C:   return "C";
  case -1:     return "TIMEOUT";
  case -2:     return "DISCONNECT";
  default:     return "?";
  }
}
#endif

static void xm_dbg_byte(const char *dir, int c) {
#if XMODEM_DEBUG
  if (c >= 0) {
    XMDBG("[XMODEM] %s %s (%02X)\n", dir, xm_name(c), c & 0xff);
  } else {
    XMDBG("[XMODEM] %s %s (%d)\n", dir, xm_name(c), c);
  }
#else
  (void)dir;
  (void)c;
#endif
}

static void xm_send_byte_dbg(int c) {
  xm_dbg_byte("tx", c);
  xfer_send_byte(c);
}

static int xm_recv_byte_dbg(int timeout_ms) {
  int c = xfer_recv_byte(timeout_ms);
  xm_dbg_byte("rx", c);
  return c;
}

static int xm_recv_byte_error_dbg(int timeout_ms, int retries) {
  int c = xfer_recv_byte_error(timeout_ms, retries);
  xm_dbg_byte("rx", c);
  return c;
}

void xmodem_fail(char *message) {
  int drained = 0;
  xfer_progress(message);
  XMDBG("[XMODEM] FAIL: %s\n", message);
  /* drain until 1s of silence, but never spin forever on a live flood */
  /* Also after ESC: the block in flight (up to 1 KB) must not land on the
   * terminal. net_receive_raw is used directly because the byte helpers
   * give up at once when a cancel is pending. */
  {
    unsigned int quiet_since = timer_get_ticks();
    while (timer_get_ticks() - quiet_since < 1000 && drained <= 4096) {
      signed int c = net_receive_raw();
      if (c == -2) break;
      if (c >= 0) { drained++; quiet_since = timer_get_ticks(); }
      else timer_delay(10);
    }
  }
  /* five, as C*Base itself sends: boards differ in how many they want */
  {
    int i;
    for (i = 0; i < 5; i++) xm_send_byte_dbg(XM_CAN);
  }
}

void xmodem_retry(char *message) {
  int drained = 0;
  xfer_progress(message);
  XMDBG("[XMODEM] RETRY: %s\n", message);
  while (xfer_recv_byte(1000) >= 0 && !xfer_cancel) {
    if (++drained > 4096) break;
  }
  xm_send_byte_dbg(XM_NAK);
}

int xmodem_checksum(int blocksize, int usecrc) {
  int i;
  unsigned short remotecrc;
  unsigned char checksum = 0;
  unsigned short crc = 0;

  if (blocksize == 128 && usecrc == 0) {
    for (i = 0; i < 128; ++i) {
      checksum += xfer_buffer[i];
    }
    XMDBG("[XMODEM] checksum local=%02X remote=%02X\n", checksum, xfer_buffer[i]);
    return checksum == xfer_buffer[i];
  } else if (blocksize == 128 && usecrc) {
    crc = crc16_calc(xfer_buffer, 128);
    remotecrc = (xfer_buffer[128]<<8) | xfer_buffer[129];
    XMDBG("[XMODEM] crc128 local=%04X remote=%04X\n", crc, remotecrc);
    return crc == remotecrc;
  } else if (blocksize == 1024 && usecrc) {
    crc = crc16_calc(xfer_buffer, 1024);
    remotecrc = (xfer_buffer[1024]<<8) | xfer_buffer[1025];
    XMDBG("[XMODEM] crc1k  local=%04X remote=%04X\n", crc, remotecrc);
    return crc == remotecrc;
  }
  return 0;
}

static unsigned char xmodem_buffer[1024];
static unsigned int xmodem_buffer_len = 0;
static int xmodem_last_payload_len = 0;
static int xmodem_recv_bytes = 0;

int xmodem_save_data(unsigned char *data, int length) {
  if (data) {
    XMDBG("[XMODEM] save_data buffer incoming length=%d pending=%u\n", length, xmodem_buffer_len);
    if (length < 0) length = 0;
    if (length > (int)sizeof(xmodem_buffer)) length = (int)sizeof(xmodem_buffer);
    /* One-block look-behind: trailing-pad trimming is only correct for the
     * genuine final block (handled at EOT flush below), so always write the
     * previously buffered block in full and hold back only the newest block.
     * (Never overwrite the held block before flushing it — doing so silently
     * drops a data block whenever the next block is all padding.) */
    if (xmodem_buffer_len) {
      if (xfer_save_data(xmodem_buffer, xmodem_buffer_len) != (int)xmodem_buffer_len) {
        XMDBG("[XMODEM] save_data write failed on buffered block len=%u\n", xmodem_buffer_len);
        return 0;
      }
    }
    memcpy(xmodem_buffer, data, length);
    xmodem_buffer_len = (unsigned int)length;
  } else {
    XMDBG("[XMODEM] save_data flush final pending=%u\n", xmodem_buffer_len);
    if (xmodem_buffer_len) {
      while (xmodem_buffer_len && xmodem_buffer[xmodem_buffer_len - 1] == XM_PAD) {
        --xmodem_buffer_len;
      }
      XMDBG("[XMODEM] final block after trim=%u\n", xmodem_buffer_len);
      if (xmodem_buffer_len) {
        if (xfer_save_data(xmodem_buffer, xmodem_buffer_len) != (int)xmodem_buffer_len) {
          XMDBG("[XMODEM] save_data write failed on final flush len=%u\n", xmodem_buffer_len);
          return 0;
        }
      }
    }
  }
  return 1;
}

int xmodem_recv(int usecrc) {
  int c;
  int blocknum, bufctr, errorcnt, blocksize;
  int nexthandshake;
  int started = 0;      /* a valid block has been accepted */
  int handshakes = 0;   /* opening handshakes sent without any block arriving */
  int garbage = 0;      /* non-header bytes seen since the last valid block */
  int retries = 0;      /* consecutive bad-block retries (flood cap) */
  int duplicates = 0;   /* consecutive repeats of an already saved block */

  xmodem_buffer_len = 0;
  xmodem_recv_bytes = 0;
  blocknum = 1;
  nexthandshake = usecrc ? XM_C : XM_NAK;

  XMDBG("[XMODEM] recv start mode=%s initial_handshake=%s\n",
        usecrc ? "CRC" : "CHECKSUM", xm_name(nexthandshake));

  /* Purge any bytes buffered before the transfer begins (e.g. the board's
   * echoed RETURN, or a trailing prompt CR) so they can't be mistaken for a
   * block header.  The X-modem spec makes the receiver responsible for
   * clearing the line before it sends its opening NAK/'C'. */
  {
    int drained = 0;
    while (xfer_recv_byte(50) >= 0) {
      ++drained;
      if (drained > 4096) break;   /* don't spin forever on a live stream */
    }
    if (drained) XMDBG("[XMODEM] purged %d stale byte(s) before start\n", drained);
  }

  xm_send_byte_dbg(nexthandshake);
  handshakes = 1;
  xfer_progress_status("Starting...", 0, 0);

  /* errorcnt counts consecutive 10 s timeouts and is only reset by a valid
   * block or EOT, so a host that keeps echoing junk can't keep us here
   * forever (the loop below no longer resets it on every pass). */
  errorcnt = 0;
  for (;;) {
    if (xfer_cancel) {
      xmodem_fail("Cancelling...");
      return 0;
    }
    if (retries > 30) {
      xmodem_fail("Too many retries");
      return 0;
    }

    while ((c = xm_recv_byte_dbg(10000)) == -1 && errorcnt < 10) {
      ++errorcnt;
      if (!started && usecrc && handshakes >= 3) {
        /* Three unanswered 'C's: the sender is probably checksum-only
         * (old C64 XMODEM). Fall back as the X-modem spec recommends. */
        XMDBG("[XMODEM] no reply to 'C', falling back to checksum mode\n");
        usecrc = 0;
        nexthandshake = XM_NAK;
        xfer_progress_status("No CRC reply, trying checksum...", 0, 0);
      }
      XMDBG("[XMODEM] recv handshake timeout retry=%d resend=%s\n", errorcnt, xm_name(nexthandshake));
      if (started || handshakes >= 3) {
        xfer_progress_status("Waiting for data...", xfer_saved_bytes, 0);
      }
      xm_send_byte_dbg(nexthandshake);
      if (!started) ++handshakes;
    }
    /* Keep re-sending the opening handshake ('C' for CRC, NAK for checksum)
     * until an actual block arrives. After the first block a timeout sends
     * NAK (= "resend the last block"), which the duplicate path below
     * absorbs; sending ACK there would let the sender run a block ahead. */

have_byte:
    switch (c) {
    case -2:
      xmodem_fail("Disconnected!");
      return 0;
    case -1:
      xmodem_fail("Timeout!");
      return 0;
    case XM_CAN:
      /* A real cancel is a run of CANs (C*Base sends five) or one CAN
       * followed by silence. A single 0x18 with data right behind it is
       * a stray byte and is ignored like other inter-block noise. */
      c = xm_recv_byte_dbg(1000);
      if (c == -2) {
        xmodem_fail("Disconnected!");
        return 0;
      }
      if (c == XM_CAN || c == -1) {
        xmodem_fail("Remote cancel!");
        return 0;
      }
      if (++garbage > 2048) {
        xmodem_fail("No XMODEM data from remote");
        return 0;
      }
      goto have_byte;   /* the byte behind the stray CAN may be a block start */
    case XM_STX:
      blocksize = 1026;
      XMDBG("[XMODEM] recv block header STX expected_block=%d\n", blocknum & 0xff);
      goto getblock;
    case XM_SOH:
      blocksize = usecrc ? 130 : 129;
      XMDBG("[XMODEM] recv block header SOH expected_block=%d\n", blocknum & 0xff);
getblock:
      c = xm_recv_byte_error_dbg(1000, 10);
      if (c != (blocknum & 255) && c != ((blocknum - 1) & 255)) {
        XMDBG("[XMODEM] wrong block got=%d expected=%d prev=%d\n", c, blocknum & 255, (blocknum - 1) & 255);
        ++retries;
        xmodem_retry("Wrong block, retrying");
        continue;
      }
      {
        int blockid = c;
        int is_duplicate = (blockid == ((blocknum - 1) & 255));
        int payload_len;
        int blockcomp = xm_recv_byte_error_dbg(1000, 10);
        if ((255 - blockcomp) != blockid) {
          XMDBG("[XMODEM] block mismatch blk=%d comp=%d\n", blockid, blockcomp);
          ++retries;
          xmodem_retry("Block mismatch, retrying");
          continue;
        }
        if (is_duplicate) {
          XMDBG("[XMODEM] duplicate block %d\n", blockid);
        }
        XMDBG("[XMODEM] receiving payload block=%d payload_plus_check=%d%s\n",
              blockid, blocksize, is_duplicate ? " (duplicate)" : "");
        for (bufctr = 0; bufctr < blocksize; ++bufctr) {
          c = xm_recv_byte_error_dbg(1000, 5);
          if (c < 0) {
            break;
          }
          xfer_buffer[bufctr] = c;
        }
        if (c < 0) {
          XMDBG("[XMODEM] lost sync bufctr=%d c=%d\n", bufctr, c);
          ++retries;
          xmodem_retry("Lost sync, retrying...");
          continue;
        }

        payload_len = blocksize & 0xfff0;
        if (!xmodem_checksum(payload_len, usecrc)) {
          ++retries;
          xmodem_retry("Checksum failed, retrying...");
          continue;
        }

        if (is_duplicate) {
          if (++duplicates > 64) {
            /* the same block over and over: the sender never sees our ACK */
            xmodem_fail("Remote keeps repeating a block");
            return 0;
          }
          xm_send_byte_dbg(XM_ACK);
          XMDBG("[XMODEM] ACK duplicate block=%d expected still=%d\n", blockid, blocknum & 0xff);
          nexthandshake = XM_NAK;
          started = 1;
          errorcnt = 0;
          garbage = 0;
          retries = 0;
          continue;
        }
        duplicates = 0;

        if (blocknum == 0) {
          XMDBG("[XMODEM] block 0 received, not saving\n");
        } else {
          if (!xmodem_save_data(xfer_buffer, payload_len)) {
            xmodem_fail("Write error!");
            return 0;
          }
          xmodem_recv_bytes += payload_len;
          xfer_progress_status("Downloading...", xmodem_recv_bytes, 0);
        }

        xm_send_byte_dbg(XM_ACK);
        nexthandshake = XM_NAK;
        started = 1;
        errorcnt = 0;
        garbage = 0;
        retries = 0;
        ++blocknum;
        XMDBG("[XMODEM] ACK sent next_expected=%d\n", blocknum & 0xff);
      }
      break;
    case XM_EOT:
      XMDBG("[XMODEM] recv EOT\n");
      if (!xmodem_save_data(NULL, 0)) {
        xmodem_fail("Write error!");
        return 0;
      }
      xm_send_byte_dbg(XM_ACK);
      xfer_progress_status("Transfer complete", xfer_saved_bytes, xfer_saved_bytes);
      return 1;
    default:
      /* Not a block header.  A compliant receiver ignores leading/interblock
       * garbage (an echoed CR, stray prompt bytes) and keeps waiting for
       * SOH/STX/EOT rather than aborting the whole transfer - but a host
       * that just streams text (user picked Receive at a menu prompt) must
       * not keep us here forever. */
      XMDBG("[XMODEM] ignoring unexpected byte=%d (%02X), still waiting for block\n",
            c, c >= 0 ? (c & 0xff) : 0);
      if (++garbage > 2048) {
        xmodem_fail("No XMODEM data from remote");
        return 0;
      }
      break;
    }
  }
}

int xmodem_load_block(int blocksize) {
  int l = xfer_load_data(xfer_buffer, blocksize);
  XMDBG("[XMODEM] load_block requested=%d got=%d\n", blocksize, l);
  if (l == 0) {
    xmodem_last_payload_len = 0;
    return 0;
  }
  xmodem_last_payload_len = l;
  if (l < blocksize) {
    /* Pad with 0x1A, except when the data itself ends in 0x1A: the receiver
     * strips the trailing run of the pad byte, so padding with the same
     * value would also eat the file's own last bytes. C*Base's X-Modem
     * pads with 0x00 in that case and strips either; do the same. */
    unsigned char pad = (xfer_buffer[l - 1] == XM_PAD) ? 0x00 : XM_PAD;
    memset(xfer_buffer + l, pad, blocksize - l);
  }
  return blocksize;
}

void xmodem_send_block(unsigned char blocknum, int blocksize, int usecrc) {
  int i;
  unsigned char cksum;
  unsigned short crc;

  XMDBG("[XMODEM] send block=%u size=%d mode=%s\n", blocknum, blocksize, usecrc ? "CRC" : "CHECKSUM");
  xm_send_byte_dbg(blocksize == 128 ? XM_SOH : XM_STX);
  xm_send_byte_dbg(blocknum & 0xff);
  xm_send_byte_dbg(0xff ^ (blocknum & 0xff));

  for (i = 0; i < blocksize; ++i) {
    xfer_send_byte(xfer_buffer[i]);
  }

  if (usecrc) {
    crc = crc16_calc(xfer_buffer, blocksize);
    XMDBG("[XMODEM] send crc=%04X\n", crc);
    xm_send_byte_dbg(crc >> 8);
    xm_send_byte_dbg(crc & 0xff);
  } else {
    cksum = 0;
    for (i = 0; i < 128; ++i) {
      cksum += xfer_buffer[i];
    }
    XMDBG("[XMODEM] send checksum=%02X\n", cksum);
    xm_send_byte_dbg(cksum);
  }
}

int xmodem_send(int send1k) {
  int c, usecrc, blocknum, bytesleft, sentbytes, blocksize;

  xfer_progress_status("Starting...", 0, xfer_file_size);

  XMDBG("[XMODEM] send start allow1k=%d waiting for receiver handshake\n", send1k);
  c = 0;
  {
    int waited = 0;
    while (c != XM_C && c != XM_NAK) {
      c = xm_recv_byte_dbg(1000);
      if (c == -2) {
        xmodem_fail("Disconnected!");
        return 0;
      }
      if (c == XM_CAN) {
        xfer_progress_status("Canceled by remote!", 0, xfer_file_size);
        return 0;
      }
      if (xfer_cancel) {
        /* tell the receiver, or it keeps sending NAKs for another minute */
        xmodem_fail("Cancelled");
        return 0;
      }
      if (c == -1 && ++waited >= 60) {
        /* The receiver never sent NAK/'C' (user picked Send at the wrong
         * prompt). Don't wait forever. */
        xmodem_fail("Receiver did not start");
        return 0;
      }
    }
  }

  /* A receiver repeats its NAK / 'C' every few seconds while the user is
   * still picking a file. Purge the queued copies: each one used to be
   * taken as a NAK for block 1, the block went out several times, and the
   * duplicate ACKs that came back then advanced us past blocks the
   * receiver had never acknowledged. */
  {
    int purged = 0;
    int p;
    /* The LAST handshake byte is the receiver's current mode. A receiver
     * that asks for CRC a few times and then falls back to checksum (C*Base
     * does after 30 s) has both kinds queued if the user took a while to
     * pick the file; taking the first one sent CRC blocks to a receiver that
     * had already switched to checksum. */
    while ((p = xm_recv_byte_dbg(100)) >= 0 && ++purged < 256) {
      if (p == XM_C || p == XM_NAK) {
        c = p;
      }
    }
  }
  usecrc = (c == XM_C) ? 1 : 0;
  XMDBG("[XMODEM] send negotiated mode=%s via %s\n", usecrc ? "CRC" : "CHECKSUM", xm_name(c));

  bytesleft = xfer_file_size;
  sentbytes = 0;
  blocknum = 1;

  xfer_progress_status("Uploading...", 0, xfer_file_size);

  blocksize = (bytesleft > 896 && send1k && usecrc) ? 1024 : 128;
  if (bytesleft > 0) {
    if (xmodem_load_block(blocksize) == 0) {
      xfer_progress_status("Read error", 0, xfer_file_size);
      return 0;
    }
    xmodem_send_block(blocknum, blocksize, usecrc);
  }
  /* (a 0-byte file sends just EOT, which yields an empty file at the receiver) */

  {
  int timeouts = 0;
  int naks = 0;          /* consecutive NAKs for the outstanding block */
  while (bytesleft > 0) {
    if (xfer_cancel) {
      xmodem_fail("Cancelling...");
      return 0;
    }
    c = xm_recv_byte_dbg(10000);
    switch (c) {
    case -2:
      xmodem_fail("Disconnected!");
      return 0;
    case -1:
      /* No ACK/NAK within 10 s: resend the outstanding block (spec), give
       * up after 10 tries so a dead receiver can't pin the UI forever. */
      if (++timeouts >= 10) {
        xmodem_fail("Timeout!");
        return 0;
      }
      XMDBG("[XMODEM] send timeout %d, resending block=%u\n", timeouts, blocknum);
      xfer_progress_status("No reply, resending...", sentbytes, xfer_file_size);
      xmodem_send_block(blocknum, blocksize, usecrc);
      break;
    case XM_CAN:
      /* One stray 0x18 in board status output must not kill the upload:
       * a real cancel is a run of CANs or CAN followed by silence. */
      c = xm_recv_byte_dbg(1000);
      if (c == -2) {
        xmodem_fail("Disconnected!");
        return 0;
      }
      if (c == XM_CAN || c == -1) {
        xfer_progress_status("Canceled by remote!", sentbytes, xfer_file_size);
        return 0;
      }
      break;
    case XM_ACK:
      timeouts = 0;
      naks = 0;
      if (blocknum != 0) {
        sentbytes += xmodem_last_payload_len;
        bytesleft -= xmodem_last_payload_len;
        if (sentbytes > xfer_file_size) {
          sentbytes = xfer_file_size;
        }
        if (bytesleft < 0) {
          bytesleft = 0;
        }
      }
      ++blocknum;
      XMDBG("[XMODEM] send ACK block complete sent=%d left=%d next_block=%u\n", sentbytes, bytesleft, blocknum);
      xfer_progress_status("Uploading...", sentbytes, xfer_file_size);
      blocksize = (bytesleft > 896 && send1k && usecrc) ? 1024 : 128;
      if (bytesleft > 0) {
        if (xmodem_load_block(blocksize) == 0) {
          xfer_progress_status("Read error", sentbytes, xfer_file_size);
          return 0;
        }
        xmodem_send_block(blocknum, blocksize, usecrc);
      }
      break;
    case XM_NAK:
      if (++naks >= 20) {
        xmodem_fail("Too many retries!");
        return 0;
      }
      XMDBG("[XMODEM] send NAK resend block=%u size=%d\n", blocknum, blocksize);
      xfer_progress_status("Resending...", sentbytes, xfer_file_size);
      xmodem_send_block(blocknum, blocksize, usecrc);
      break;
    default:
      XMDBG("[XMODEM] send ignoring byte=%d (%02X)\n", c, c >= 0 ? (c & 0xff) : 0);
      break;
    }
  }
  }

  xfer_progress_status("Finishing...", sentbytes, xfer_file_size);
  /* EOT is repeated until it is acknowledged (some receivers NAK the first
   * one on purpose). Without an ACK we do not know the receiver closed the
   * file, so don't report success. */
  {
    int tries;
    for (tries = 0; tries < 5 && !xfer_cancel; tries++) {
      xm_send_byte_dbg(XM_EOT);
      c = xm_recv_byte_dbg(10000);
      if (c == XM_ACK) {
        xfer_progress_status("Transfer complete", xfer_file_size, xfer_file_size);
        return 1;
      }
      if (c == -2) {
        xmodem_fail("Disconnected!");
        return 0;
      }
    }
  }
  xmodem_fail("Receiver did not confirm the end of file");
  return 0;
}
