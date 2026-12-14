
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


/*
 * MQTT 3.1.1 QoS 0 PUBLISH 报文生成
 *
 * buffer       ：输出报文缓冲区
 * buffer_size  ：缓冲区最大容量
 * topic        ：MQTT Topic
 * payload      ：上传的数据内容
 *
 * 返回值：
 * > 0 ：成功，返回报文实际长度
 * 0   ：失败
 *
 * 使用 QoS 0，不包含 Packet Identifier。
 */
uint16_t MQTT_BuildPublish(
    uint8_t *buffer,
    uint16_t buffer_size,
    const char *topic,
    const char *payload)
{
    uint32_t topic_length;
    uint32_t payload_length;
    uint32_t remaining_length;
    uint32_t required_length;
    uint32_t value;
    uint16_t pos = 0U;

    /* 检查参数 */
    if (buffer == NULL ||
        topic == NULL ||
        payload == NULL)
    {
        return 0U;
    }

    topic_length = (uint32_t)strlen(topic);
    payload_length = (uint32_t)strlen(payload);

    if (topic_length == 0U ||
        topic_length > 65535U)
    {
        return 0U;
    }

    /*
     * Remaining Length：
     * Topic 长度字段 2 字节
     * Topic 内容
     * Payload 内容
     */
    remaining_length =
        2U + topic_length + payload_length;

    /* MQTT Remaining Length 最大值 */
    if (remaining_length > 268435455U)
    {
        return 0U;
    }

    /* 计算完整报文长度 */
    required_length = 1U;
    value = remaining_length;

    do
    {
        required_length++;
        value /= 128U;
    }
    while (value > 0U);

    required_length += remaining_length;

    if (required_length > buffer_size ||
        required_length > 65535U)
    {
        return 0U;
    }

    /* ================= 固定报头 ================= */

    /* PUBLISH，QoS 0，RETAIN=0 */
    buffer[pos++] = 0x30U;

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

    /* Topic 长度，高字节在前 */
    buffer[pos++] = (uint8_t)(topic_length >> 8);
    buffer[pos++] = (uint8_t)(topic_length & 0xFFU);

    /* Topic 内容 */
    memcpy(
        &buffer[pos],
        topic,
        topic_length
    );

    pos += (uint16_t)topic_length;

    /* ================= Payload ================= */

    memcpy(
        &buffer[pos],
        payload,
        payload_length
    );

    pos += (uint16_t)payload_length;

    return pos;
}

