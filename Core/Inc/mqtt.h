
#ifndef __MQTT_H
#define __MQTT_H

#include <stdint.h>


/* MQTT 3.1.1 CONNECT 报文生成接口 */

/*
 * 生成 MQTT CONNECT 报文。
 *
 * buffer       ：输出报文缓冲区
 * buffer_size  ：缓冲区最大容量
 * client_id    ：MQTT 客户端 ID
 * keep_alive   ：心跳时间，单位秒
 *
 * 返回值：
 * > 0 ：成功，返回报文实际长度
 * 0   ：失败
 */
uint16_t MQTT_BuildConnect(
    uint8_t *buffer,
    uint16_t buffer_size,
    const char *client_id,
    uint16_t keep_alive
);

#endif
