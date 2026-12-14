
#ifndef __MQTT_H
#define __MQTT_H

#include <stdint.h>

/* MQTT 3.1.1 CONNECT 报文生成接口 */
uint16_t MQTT_BuildConnect(
    uint8_t *buffer,
    uint16_t buffer_size,
    const char *client_id,
    uint16_t keep_alive
);

/* MQTT 3.1.1 QoS 0 PUBLISH 报文生成接口 */
uint16_t MQTT_BuildPublish(
    uint8_t *buffer,
    uint16_t buffer_size,
    const char *topic,
    const char *payload
);

#endif
