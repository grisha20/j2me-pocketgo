/* ------------------------------------------------------------------
 * Copyright (C) 2009 Martin Storsjo
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions
 * and limitations under the License.
 * -------------------------------------------------------------------
 */

#include <sp_dec.h>
#include <amrdecode.h>
#include <stdint.h>

extern "C" {

void *amrnb_dec_init(void) {
    void *ptr = NULL;
    GSMInitDecode(&ptr, (Word8 *)"Decoder");
    return ptr;
}

void amrnb_dec_decode(void *state, const uint8_t *in, int16_t *out, int bfi) {
    unsigned char type = (in[0] >> 3) & 0x0f;
    in++;
    if (bfi) {
        type = AMR_NO_DATA;
    }
    AMRDecode(state, (enum Frame_Type_3GPP)type, (UWord8 *)in, (Word16 *)out, MIME_IETF);
}

void amrnb_dec_exit(void *state) {
    GSMDecodeFrameExit(&state);
}

}
