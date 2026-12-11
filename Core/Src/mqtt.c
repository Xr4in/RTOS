
#include "mqtt.h"
#include <string.h>

/*
 * MQTT 3.1.1 CONNECT 报文生成
 *
 * 暂不支持用户名和密码。
 * 使用 Clean Session 模式。
 */
uint16_t MQTT_BuildConnect(
    uint8_t *buffer,
    uint16_t buffer_size,
    const char *client_id,
    uint16_t keep_alive)
{
    uint32_t remaining_length;
    uint32_t required_length;
    uint32_t client_id_length;
    uint32_t value;
    uint16_t pos = 0U;

    /* 检查参数 */
    if (buffer == NULL || client_id == NULL)
    {
        return 0U;
    }

    client_id_length = (uint32_t)strlen(client_id);

    if (client_id_length == 0U ||
        client_id_length > 65535U)
    {
        return 0U;
    }

    /*
     * MQTT CONNECT 报文：
     *
     * Variable Header：10 字节
     * Payload：2 字节长度 + Client ID
     */
    remaining_length = 10U + 2U + client_id_length;

    /* 计算完整报文长度 */
    required_length = 1U + remaining_length;

    /* MQTT Remaining Length 使用变长编码 */
    value = remaining_length;

    do
    {
        required_length++;
        value /= 128U;
    }
    while (value > 0U);

    if (required_length > buffer_size)
    {
        return 0U;
    }

    /* ================= 固定报头 ================= */

    /* MQTT CONNECT 报文类型 */
    buffer[pos++] = 0x10U;

    /* Remaining Length 变长编码 */
    value = remaining_length;

    do
    {
        uint8_t encoded_byte;

        encoded_byte = (uint8_t)(value % 128U);
        value /= 128U;

        if (value > 0U)
        {
            encoded_byte |= 0x80U;
        }

        buffer[pos++] = encoded_byte;

    }
    while (value > 0U);

    /* ================= 可变报头 ================= */

    /* Protocol Name: MQTT */
    buffer[pos++] = 0x00U;
    buffer[pos++] = 0x04U;

    buffer[pos++] = 'M';
    buffer[pos++] = 'Q';
    buffer[pos++] = 'T';
    buffer[pos++] = 'T';

    /* Protocol Level: MQTT 3.1.1 */
    buffer[pos++] = 0x04U;

    /* Connect Flags: Clean Session */
    buffer[pos++] = 0x02U;

    /* Keep Alive，高字节在前 */
    buffer[pos++] = (uint8_t)(keep_alive >> 8);
    buffer[pos++] = (uint8_t)(keep_alive & 0xFFU);

    /* ================= Payload ================= */

    /* Client ID 长度，高字节在前 */
    buffer[pos++] = (uint8_t)(client_id_length >> 8);
    buffer[pos++] = (uint8_t)(client_id_length & 0xFFU);

    /* Client ID 内容 */
    memcpy(
        &buffer[pos],
        client_id,
        client_id_length
    );

    pos += (uint16_t)client_id_length;

    return pos;
}
