/* Voice memories (shackbox-modes crates/voicemem,
 * crates/shackbox-ffi/src/voicemem_if.rs): record receive or mic PCM into
 * a small record on the card and play it back, in pieces (nothing holds a
 * whole recording).
 *
 * A record file (VMEM1.SBV .. VMEM8.SBV): a 40-byte header, then IMA ADPCM
 * data (4 bits a sample, two samples a byte, high nibble first; 8 kHz is
 * 4000 bytes a second). The header (little-endian): "SBVM", version 1,
 * codec 1, mode, 0, rate u16, 0 u16, samples u32, data bytes u32, 0 u32,
 * name 12 bytes NUL-padded, CRC-32 (zip's) of header bytes 0..35 and then
 * the data. The header is made last: write 40 bytes of space first and the
 * header over them at the end (or write the data to a temporary file).
 *
 * Playback output is PCM to hand to the audio path; sending it on the air
 * is the firmware's transmit path, behind the transmit switch, power cap,
 * SWR trip and watchdog. PC-tested only. One task; integers and pointers
 * only. */
#ifndef SHACKBOX_VOICEMEM_H
#define SHACKBOX_VOICEMEM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SBX_VM_HEADER 40
#define SBX_VM_SLOTS  8

/* Record. begin: 1 if started (name may be NULL; rate 1..65535). push:
 * data bytes written to out (cap >= n/2 + 1 to take every sample),
 * *taken (may be NULL) the samples used; -1 if not recording. finish:
 * the last byte to tail (returns 0 or 1; -1 if not recording) and the
 * header. */
int sbx_vm_rec_begin(const char *name, int mode, int rate, uint32_t max_samples);
int sbx_vm_rec_push(const int16_t *pcm, int n, uint8_t *out, int cap, int *taken);
int sbx_vm_rec_full(void);
int sbx_vm_rec_finish(uint8_t *tail, uint8_t header[SBX_VM_HEADER]);

/* Play. begin: 0, or -1 magic, -2 version, -3 codec, -4 fields, -6 NULL.
 * push: samples written (cap >= 2), *taken the bytes used; -1 if not
 * playing. finish: 0 all there and CRC right, -5 CRC, -6 short, -7 not
 * playing. Play the samples as they come, but treat a record as damaged
 * (say so on screen) when finish fails. */
int      sbx_vm_play_begin(const uint8_t header[SBX_VM_HEADER]);
int      sbx_vm_play_push(const uint8_t *data, int n, int *taken, int16_t *pcm, int cap);
uint32_t sbx_vm_play_samples(void);
int      sbx_vm_play_rate(void);
int      sbx_vm_play_finish(void);

/* Slots 0..7. file: the 8.3 name (13 bytes with NUL), 1 if a slot. set:
 * the header read from that file, or NULL when missing; 1 if now used.
 * first_free: -1 when all used. ms: length, 0 when free. */
int      sbx_vm_slot_file(int slot, char name[13]);
int      sbx_vm_slot_set(int slot, const uint8_t header[SBX_VM_HEADER]);
int      sbx_vm_slot_first_free(void);
uint32_t sbx_vm_slot_ms(int slot);

/* Export: a 16-bit mono PCM WAV header; write the decoded samples after
 * it (little-endian). */
void sbx_vm_wav_header(uint32_t samples, uint32_t rate, uint8_t out[44]);

#ifdef __cplusplus
}
#endif
#endif
