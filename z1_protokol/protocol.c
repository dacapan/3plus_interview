#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "protocol.h"

#define MAX_PAYLOAD 192u
#define TRAILER_SIZE 2u // cls + crc14
#define RAW_FRAME_MAX (MAX_PAYLOAD + TRAILER_SIZE)
#define COBS_OVERHEAD(len) ((len) / 254u + 1u)
#define DELIMITER_BYTES 2u
#define TOTAL_OVERHEAD (TRAILER_SIZE + COBS_OVERHEAD(RAW_FRAME_MAX) + DELIMITER_BYTES)

#define TELEMETRY_PAYLOAD_LEN 6u
#define CONFIG_PAYLOAD_LEN_MIN 4u
#define CONFIG_PAYLOAD_LEN_MAX 12u
#define BLOCK_PAYLOAD_LEN_MAX 192u

typedef struct raw_frame
{
    uint8_t payload_len;
    const uint8_t *payload;
    uint8_t cls;
} raw_frame_t;

typedef enum decoder_state
{
    DECODER_STATE_WAITING,
    DECODER_STATE_RECEIVING,
    DECODER_STATE_DISCARDING
} decoder_state_t;
    
static decoder_state_t state = DECODER_STATE_RECEIVING;

uint8_t rxBuffer[RAW_FRAME_MAX + COBS_OVERHEAD(RAW_FRAME_MAX)];
static size_t rxBufferIndex = 0;

static wire_cb_t decoder_cb = NULL;
static void *decoder_user = NULL;

static uint16_t calculate_crc14(const uint8_t *bytes, size_t len)
{
    static const uint16_t lut[16] = {
        0x0000u, 0x0645u, 0x0C8Au, 0x0ACFu,
        0x1914u, 0x1F51u, 0x159Eu, 0x13DBu,
        0x3228u, 0x346Du, 0x3EA2u, 0x38E7u,
        0x2B3Cu, 0x2D79u, 0x27B6u, 0x21F3u
    };

    uint16_t crc = 0x00u;

    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)bytes[i] << 6;

        for (unsigned nibble = 0; nibble < 2; nibble++) {
            uint16_t index = crc >> 10;
            crc = (uint16_t)(((crc << 4) & 0x3FFFu) ^ lut[index]);
        }
    }

    return crc;
}

void cobs_encode(const uint8_t *input, uint8_t *output, size_t length, size_t *encoded_length)
{
    size_t inputIndex = 0;
    size_t outputIndex = 1;
    size_t codeIndex = 0; // index of the last zero byte in the output

    while(inputIndex < length)
    {
        if(input[inputIndex] == 0x00)
        {
            output[codeIndex] = (outputIndex - codeIndex);
            codeIndex = outputIndex++;
        }
        else
        {
            output[outputIndex++] = input[inputIndex];
        }
        inputIndex++;
        if (outputIndex - codeIndex == 255) 
        {
            output[codeIndex] = 0xff;
            codeIndex = outputIndex++;
            // byteStuffNum++;
        }
    };
    output[codeIndex] = (outputIndex - codeIndex);
    output[outputIndex++] = 0;
    *encoded_length = outputIndex;
}

wire_status_t cobs_decode(const uint8_t *input, size_t input_length, uint8_t *output, size_t *decoded_length)
{
    size_t inputIndex = 0;
    size_t outputIndex = 0;

    *decoded_length = 0;
    
    if (input_length == 0)
        return WIRE_TRUNCATED;

    while (inputIndex < input_length)
    {
        uint8_t code = input[inputIndex++];

        if (code == 0)
            return WIRE_BAD_CHECK;
        // broj ne-nultih bajtova koji slijede nakon ovog koda
        size_t count = (size_t)code - 1u;

        if (count > input_length - inputIndex)
            return WIRE_TRUNCATED;

        if (count > RAW_FRAME_MAX - outputIndex)
            return WIRE_OVERFLOW;

        for (size_t i = 0; i < count; i++)
        {
            if (input[inputIndex] == 0)
                return WIRE_BAD_CHECK;

            output[outputIndex++] = input[inputIndex++];
        }

        if (code != 0xFFu && inputIndex < input_length)
        {
            if (outputIndex == RAW_FRAME_MAX)
                return WIRE_OVERFLOW;

            output[outputIndex++] = 0;
        }
    }

    *decoded_length = outputIndex;
    return WIRE_OK;
}

#ifndef COBS_TEST
static int is_wire_class(uint8_t cls)
{
    return cls <= WIRE_CLS_BLOCK;
}

uint8_t serialize_frame(const raw_frame_t *frame, uint8_t *frame_buff)
{
    if(frame->payload_len > MAX_PAYLOAD)
        return 0;
    if (frame->payload_len != 0u)
        memmove(frame_buff, frame->payload, frame->payload_len);
    uint8_t *trailer_bytes = &frame_buff[frame->payload_len];
    trailer_bytes[0] = (uint8_t)(frame->cls << 6);
    uint16_t crc14 = calculate_crc14(frame_buff, frame->payload_len + 1u);
    uint16_t trailer = ((uint16_t)frame->cls << 14) | crc14;
    trailer_bytes[0] = (uint8_t)(trailer >> 8);
    trailer_bytes[1] = (uint8_t)(trailer & 0xff);
    return frame->payload_len + TRAILER_SIZE;
}

wire_status_t deserialize_frame(uint8_t *frame_buff, size_t decoded_length, raw_frame_t *frame)
{
    if (decoded_length < TRAILER_SIZE)
        return WIRE_TRUNCATED;

    size_t payload_len = decoded_length - TRAILER_SIZE;

    if (payload_len > MAX_PAYLOAD)
        return WIRE_BAD_LEN;

    frame->payload_len = (uint8_t)payload_len;

    uint8_t *trailer_bytes = &frame_buff[payload_len];
    frame->cls = trailer_bytes[0] >> 6;
    if (!is_wire_class(frame->cls))
        return WIRE_BAD_CHECK;
        
    uint16_t trailer = ((uint16_t)trailer_bytes[0] << 8) | trailer_bytes[1];
    uint16_t crc14 = trailer & 0x3FFFu;
    trailer_bytes[0] &= 0xC0u;
    uint16_t calc_crc14 = calculate_crc14(frame_buff, payload_len + 1u);
    if(crc14 != calc_crc14)
        return WIRE_BAD_CHECK;
    frame->payload = frame_buff;
    return WIRE_OK;
}

size_t wire_encode(uint8_t cls, const uint8_t *payload, size_t len,
                   uint8_t *out, size_t out_cap)
{
    size_t encoded_length = 0;
    
    if(!is_wire_class(cls) || len > MAX_PAYLOAD || out_cap < (len + TOTAL_OVERHEAD))
    {
        return 0;
    }

    raw_frame_t frame;
    frame.cls = cls;
    frame.payload_len = len;
    frame.payload = payload;
    size_t raw_length = serialize_frame(&frame, &out[2]);
    if (raw_length == 0)
        return 0;

    out[0] = 0x00;
    cobs_encode(&out[2], &out[1], raw_length, &encoded_length);

    return encoded_length + 1u;
}

/* Reset dekodera prije prvog bajta. */
void wire_decoder_reset(wire_cb_t cb, void *user)
{
    state = DECODER_STATE_WAITING;
    rxBufferIndex = 0;
    decoder_cb = cb;
    decoder_user = user;
}

/* Jedan bajt sa zice. */
void wire_decoder_feed(uint8_t b)
{
    switch (state)
    {
        case DECODER_STATE_WAITING:
            if (b == 0x00)
                state = DECODER_STATE_RECEIVING;
            return;

        case DECODER_STATE_DISCARDING:
            if (b == 0x00)
            {
                state = DECODER_STATE_RECEIVING;
                if (decoder_cb != NULL)
                    decoder_cb(WIRE_OVERFLOW, 0, NULL, 0, decoder_user);
            }
            return;

        case DECODER_STATE_RECEIVING:
            if (b != 0x00)
            {
                if (rxBufferIndex == sizeof rxBuffer)
                {
                    rxBufferIndex = 0;
                    state = DECODER_STATE_DISCARDING;
                }
                else
                {
                    rxBuffer[rxBufferIndex++] = b;
                }
                return;
            }
            break;
    }

    size_t encoded_length = rxBufferIndex;
    rxBufferIndex = 0;
    if (encoded_length == 0 || decoder_cb == NULL)
        return;

    uint8_t frameBytes[RAW_FRAME_MAX];
    raw_frame_t frame;
    size_t decoded_length = 0;
    wire_status_t wireStatus = cobs_decode(rxBuffer, encoded_length, frameBytes, &decoded_length);
    if (wireStatus == WIRE_OK)
        wireStatus = deserialize_frame(frameBytes, decoded_length, &frame);

    if (wireStatus == WIRE_OK)
        decoder_cb(wireStatus, frame.cls, frame.payload, frame.payload_len, decoder_user);
    else
        decoder_cb(wireStatus, 0, NULL, 0, decoder_user);
}

#endif //COBS_TEST


