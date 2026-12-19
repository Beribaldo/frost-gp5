#ifndef FROST_EXPRESSION_WIRE_H
#define FROST_EXPRESSION_WIRE_H
/* Expression pedal, controller -> DSP (docs/MIDI%20Command.md). A light command:
 * the DSP only stores the value, so a pedal sweep does not cost a slot write per step.
 * Request (12 bytes): [u16 cmd][u16 len] kind, value 0..127 (MIDI CC 102).
 *   kind 1: WAH position (read by WAH blocks with EXP ON).
 *   kind 2: input volume ahead of the chain, square taper, 127 = unity (volatile;
 *           the controller sends 127 while a WAH with EXP ON is switched on).
 * Reply (8 bytes): [u16 cmd][u16 len] status (FROST_SLOT_APPLIED or an error). */
#define FROST_EXPRESSION_COMMAND 0x7f52u
#define FROST_EXPRESSION_REQUEST_BYTES 12u
#define FROST_EXPRESSION_REPLY_BYTES 8u
#endif
