#include "lvgl/lvgl.h"
#include "lvgl/demos/lv_demos.h"
#include "lv_drivers/display/fbdev.h"
#include "lv_drivers/indev/evdev.h"
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include <sys/time.h>
#include <stdio.h>
#define DISP_BUF_SIZE (480 * 800)
#include "GUI/ui.h"
#include "weather_api.h"


#include <sys/types.h> 
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include "cJSON.h"
#include <sys/ioctl.h>
#include <fcntl.h>

// 传感器界限值宏定义
#define TEMP_THRESHOLD 25.0f
#define HUMIDITY_THRESHOLD 100
#define LIGHT_THRESHOLD 60
#define CO2_THRESHOLD 40
#define SOIL_HUMIDITY_THRESHOLD 100
#define SOIL_TEMP_THRESHOLD 25.0f

// 蜂鸣器控制宏
#define BEEP_ON 0
#define BEEP_OFF 1

// 定义传感器数据结构体(按云端属性顺序：CO2浓度、光照强度、温度、湿度、土壤水分、土壤温度)
typedef struct {
    int CO2Concentration;   // CO2浓度(int类型)
    int LightIntensity;     // 光照强度(int类型)
    float Temperature;      // 温度(decimal类型,使用float)
    int Humidity;           // 湿度(int类型)
    int SoilMoisture;       // 土壤水分(int类型)
    int SoilTemperature;    // 土壤温度(int类型)
    bool LightStatus;       // 照明状态(bool类型, false:关闭, true:开启)
    bool SprinklerStatus;   // 喷淋状态(bool类型, false:关闭, true:开启)
    bool ACStatus;          // 空调状态(bool类型, false:关闭, true:开启)
} SensorData;

// UI更新参数结构体
typedef struct {
    lv_obj_t *label;        // 要更新的标签对象
    char text[20];          // 要显示的文本
} UIUpdateParams;

// 蜂鸣器控制函数
int beep_fd = -1;
int beep_should_alarm = 0;  // 是否应该报警（自动报警）
int beep_manual_enabled = 1;  // 蜂鸣器手动开关状态（1=开启，0=关闭），默认开启
pthread_mutex_t beep_mutex = PTHREAD_MUTEX_INITIALIZER;

void beep_init(void) {
    beep_fd = open("/dev/beep", O_RDWR);
    if (beep_fd == -1) {
        perror("open /dev/beep");
    }
}

void beep_on(void) {
    if (beep_fd != -1) {
        ioctl(beep_fd, BEEP_ON, 1);
    }
}

void beep_off(void) {
    if (beep_fd != -1) {
        ioctl(beep_fd, BEEP_OFF, 1);
    }
}

// 蜂鸣器控制线程
void *beep_control_thread(void *arg) {
    while (1) {
        pthread_mutex_lock(&beep_mutex);
        int should_alarm = beep_should_alarm;
        int manual_enabled = beep_manual_enabled;
        pthread_mutex_unlock(&beep_mutex);
        
        // 蜂鸣器响的条件：有自动报警需求且手动开关开启
        if (should_alarm && manual_enabled) {
            beep_on();
            sleep(2);
            beep_off();
        }
        
        sleep(2);
    }
    return NULL;
}

// 设备自动控制状态跟踪变量
// 用于跟踪设备是否被自动打开过,以及是否被用户手动关闭
typedef struct {
    int auto_enabled;       // 是否被自动打开过
    int manually_disabled;  // 是否被用户手动关闭
} DeviceControlState;

DeviceControlState temp_device = {0, 0};      // 温度设备(空调)
DeviceControlState humidity_device = {0, 0};  // 湿度设备(喷淋)
DeviceControlState light_device = {0, 0};    // 光照设备(遮阳)
DeviceControlState co2_device = {0, 0};      // CO2设备(风扇)
DeviceControlState soil_humidity_device = {0, 0};  // 土壤湿度设备(灯3)
DeviceControlState soil_temp_device = {0, 0};       // 土壤温度设备(灯4)

// 声明LED控制函数
void control_led(int led_num, int on_off);

// 异步开关控制函数,用于在主线程中更新UI开关状态
typedef struct {
    lv_obj_t *switch_obj;   // 要更新的开关对象
    bool state;             // 开关状态
} SwitchUpdateParams;

void async_update_switch(void *param) {
    if (param == NULL) return;
    
    SwitchUpdateParams *updateParams = (SwitchUpdateParams *)param;
    if (updateParams->switch_obj != NULL) {
        if (updateParams->state) {
            lv_obj_add_state(updateParams->switch_obj, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(updateParams->switch_obj, LV_STATE_CHECKED);
        }
    }
    
    free(param);
}

// 传感器数据检查和自动控制函数
void check_sensor_data_and_control(SensorData *sensor_data) {
    int alarm_triggered = 0;
    
    // 检查温度
    if (sensor_data->Temperature > TEMP_THRESHOLD) {
        alarm_triggered = 1;
        printf("[自动控制] 温度 %.1f 超过界限 %.1f\n", sensor_data->Temperature, TEMP_THRESHOLD);
        
        // 如果设备没有被手动关闭过,则自动打开
        if (!temp_device.manually_disabled && !temp_device.auto_enabled) {
            temp_device.auto_enabled = 1;
            
            // 更新UI开关状态
            SwitchUpdateParams *temp_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (temp_switch_params != NULL) {
                temp_switch_params->switch_obj = ui_Switch4;
                temp_switch_params->state = true;
                lv_async_call(async_update_switch, temp_switch_params);
            }
            
            // 触发控制函数
            control_led(4, 1);
            printf("[自动控制] 自动打开空调(4号LED)\n");
        }
    } else {
        // 温度低于界限值,关闭设备并重置状态
        if (temp_device.auto_enabled) {
            temp_device.auto_enabled = 0;
            temp_device.manually_disabled = 0;
            
            // 更新UI开关状态
            SwitchUpdateParams *temp_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (temp_switch_params != NULL) {
                temp_switch_params->switch_obj = ui_Switch4;
                temp_switch_params->state = false;
                lv_async_call(async_update_switch, temp_switch_params);
            }
            
            // 触发控制函数
            control_led(4, 0);
            printf("[自动控制] 温度恢复正常,关闭空调(4号LED)\n");
        }
    }
    
    // 检查湿度
    if (sensor_data->Humidity > HUMIDITY_THRESHOLD) {
        alarm_triggered = 1;
        printf("[自动控制] 湿度 %d 超过界限 %d\n", sensor_data->Humidity, HUMIDITY_THRESHOLD);
        
        if (!humidity_device.manually_disabled && !humidity_device.auto_enabled) {
            humidity_device.auto_enabled = 1;
            
            // 更新UI开关状态
            SwitchUpdateParams *humidity_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (humidity_switch_params != NULL) {
                humidity_switch_params->switch_obj = ui_Switch5;
                humidity_switch_params->state = true;
                lv_async_call(async_update_switch, humidity_switch_params);
            }
            
            // 触发控制函数
            control_led(1, 1);
            printf("[自动控制] 自动打开喷淋(1号LED)\n");
        }
    } else {
        if (humidity_device.auto_enabled) {
            humidity_device.auto_enabled = 0;
            humidity_device.manually_disabled = 0;
            
            // 更新UI开关状态
            SwitchUpdateParams *humidity_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (humidity_switch_params != NULL) {
                humidity_switch_params->switch_obj = ui_Switch5;
                humidity_switch_params->state = false;
                lv_async_call(async_update_switch, humidity_switch_params);
            }
            
            // 触发控制函数
            control_led(1, 0);
            printf("[自动控制] 湿度恢复正常,关闭喷淋(1号LED)\n");
        }
    }
    
    // 检查光照强度
    if (sensor_data->LightIntensity > LIGHT_THRESHOLD) {
        alarm_triggered = 1;
        printf("[自动控制] 光照强度 %d 超过界限 %d\n", sensor_data->LightIntensity, LIGHT_THRESHOLD);
        
        if (!light_device.manually_disabled && !light_device.auto_enabled) {
            light_device.auto_enabled = 1;
            
            // 更新UI开关状态
            SwitchUpdateParams *light_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (light_switch_params != NULL) {
                light_switch_params->switch_obj = ui_Switch6;
                light_switch_params->state = true;
                lv_async_call(async_update_switch, light_switch_params);
            }
            
            // 触发控制函数
            control_led(2, 1);
            printf("[自动控制] 自动打开遮阳(2号LED)\n");
        }
    } else {
        if (light_device.auto_enabled) {
            light_device.auto_enabled = 0;
            light_device.manually_disabled = 0;
            
            // 更新UI开关状态
            SwitchUpdateParams *light_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (light_switch_params != NULL) {
                light_switch_params->switch_obj = ui_Switch6;
                light_switch_params->state = false;
                lv_async_call(async_update_switch, light_switch_params);
            }
            
            // 触发控制函数
            control_led(2, 0);
            printf("[自动控制] 光照强度恢复正常,关闭遮阳(2号LED)\n");
        }
    }
    
    // 检查CO2浓度
    if (sensor_data->CO2Concentration > CO2_THRESHOLD) {
        alarm_triggered = 1;
        printf("[自动控制] CO2浓度 %d 超过界限 %d\n", sensor_data->CO2Concentration, CO2_THRESHOLD);
        
        if (!co2_device.manually_disabled && !co2_device.auto_enabled) {
            co2_device.auto_enabled = 1;
            
            // 更新UI开关状态
            SwitchUpdateParams *co2_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (co2_switch_params != NULL) {
                co2_switch_params->switch_obj = ui_Switch1;
                co2_switch_params->state = true;
                lv_async_call(async_update_switch, co2_switch_params);
            }
            
            // 触发控制函数
            control_led(1, 1);
            printf("[自动控制] 自动打开风扇(1号LED)\n");
        }
    } else {
        if (co2_device.auto_enabled) {
            co2_device.auto_enabled = 0;
            co2_device.manually_disabled = 0;
            
            // 更新UI开关状态
            SwitchUpdateParams *co2_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
            if (co2_switch_params != NULL) {
                co2_switch_params->switch_obj = ui_Switch1;
                co2_switch_params->state = false;
                lv_async_call(async_update_switch, co2_switch_params);
            }
            
            // 触发控制函数
            control_led(1, 0);
            printf("[自动控制] CO2浓度恢复正常,关闭风扇(1号LED)\n");
        }
    }
    
    // 检查土壤湿度(不触发蜂鸣器报警)
    if (sensor_data->SoilMoisture > SOIL_HUMIDITY_THRESHOLD) {
        printf("[自动控制] 土壤湿度 %d 超过界限 %d\n", sensor_data->SoilMoisture, SOIL_HUMIDITY_THRESHOLD);
        
        if (!soil_humidity_device.manually_disabled && !soil_humidity_device.auto_enabled) {
            soil_humidity_device.auto_enabled = 1;
            control_led(3, 1);
            printf("[自动控制] 自动打开灯3\n");
        }
    } else {
        if (soil_humidity_device.auto_enabled) {
            soil_humidity_device.auto_enabled = 0;
            soil_humidity_device.manually_disabled = 0;
            control_led(3, 0);
            printf("[自动控制] 土壤湿度恢复正常,关闭灯3\n");
        }
    }
    
    // 检查土壤温度(不触发蜂鸣器报警)
    if (sensor_data->SoilTemperature > SOIL_TEMP_THRESHOLD) {
        printf("[自动控制] 土壤温度 %d 超过界限 %.1f\n", sensor_data->SoilTemperature, SOIL_TEMP_THRESHOLD);
        
        if (!soil_temp_device.manually_disabled && !soil_temp_device.auto_enabled) {
            soil_temp_device.auto_enabled = 1;
            control_led(4, 1);
            printf("[自动控制] 自动打开灯4\n");
        }
    } else {
        if (soil_temp_device.auto_enabled) {
            soil_temp_device.auto_enabled = 0;
            soil_temp_device.manually_disabled = 0;
            control_led(4, 0);
        }
    }
    
    // 如果有参数超过界限值,设置蜂鸣器报警标志
    pthread_mutex_lock(&beep_mutex);
    beep_should_alarm = alarm_triggered;
    pthread_mutex_unlock(&beep_mutex);
}

// 异步UI更新函数,将在主线程中执行
void async_update_label(void *param) {
    if (param == NULL) return;
    
    UIUpdateParams *updateParams = (UIUpdateParams *)param;
    if (updateParams->label != NULL) {
        lv_label_set_text(updateParams->label, updateParams->text);
    }
    
    // 释放内存
    free(param);
}

// 封装UDP客户端功能为一个线程函数
void *udp_client_task(void *arg) {
    // 1. 创建套接字
    int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd == -1)
    {
        perror("socket： ");
        pthread_exit(NULL);
    }
    
    // 2. 要去设置服务端/接收端的IP地址和端口号
    struct sockaddr_in server_info;
    bzero(&server_info, sizeof(server_info));   // 初始化
    server_info.sin_family = AF_INET;   // 选择地址族为IPV4
    server_info.sin_port = htons(50000);    // 设置端口号50000,要用htons来转成网络端口号
    server_info.sin_addr.s_addr = inet_addr("192.168.103.130"); // 设置ip地址,要用inet_addr来实现转成网络IP号
    socklen_t len = sizeof(struct sockaddr_in);
    
    // 3. 发送数据和接收服务器指令
    SensorData sensor_data;
    char buffer[32];
    
    while(1)
    {
        // 从LVGL标签获取数据并填充到结构体
        if (ui_Label6 != NULL) {
            const char *co2_text = lv_label_get_text(ui_Label6);
            if (co2_text != NULL) {
                sensor_data.CO2Concentration = atoi(co2_text);
            }
        }
        
        if (ui_Label8 != NULL) {
            const char *light_text = lv_label_get_text(ui_Label8);
            if (light_text != NULL) {
                sensor_data.LightIntensity = atoi(light_text);
            }
        }
        
        if (ui_Temperature != NULL) {
            const char *temp_text = lv_label_get_text(ui_Temperature);
            if (temp_text != NULL) {
                sensor_data.Temperature = atof(temp_text);  // 使用atof转换为float
            }
        }
        
        if (ui_Label4 != NULL) {
            const char *humidity_text = lv_label_get_text(ui_Label4);
            if (humidity_text != NULL) {
                sensor_data.Humidity = atoi(humidity_text);
            }
        }
        
        if (ui_Label12 != NULL) {
            const char *soil_humidity_text = lv_label_get_text(ui_Label12);
            if (soil_humidity_text != NULL) {
                sensor_data.SoilMoisture = atoi(soil_humidity_text);
            }
        }
        
        if (ui_Label10 != NULL) {
            const char *soil_temp_text = lv_label_get_text(ui_Label10);
            if (soil_temp_text != NULL) {
                sensor_data.SoilTemperature = atoi(soil_temp_text);
            }
        }
        
        // 获取照明、喷淋、空调的开关状态
        if (ui_Switch3 != NULL) {
            sensor_data.LightStatus = lv_obj_has_state(ui_Switch3, LV_STATE_CHECKED) ? 1 : 0;
        }
        
        if (ui_Switch4 != NULL) {
            sensor_data.SprinklerStatus = lv_obj_has_state(ui_Switch4, LV_STATE_CHECKED) ? 1 : 0;
        }
        
        if (ui_Switch5 != NULL) {
            sensor_data.ACStatus = lv_obj_has_state(ui_Switch5, LV_STATE_CHECKED) ? 1 : 0;
        }
        
        // 打印要发送的数据
        printf("[UDP] 发送数据：CO2浓度=%d, 光照强度=%d, 温度=%.1f, 湿度=%d, 土壤水分=%d, 土壤温度=%d, 照明状态=%d, 喷淋状态=%d, 空调状态=%d\n", 
               sensor_data.CO2Concentration, sensor_data.LightIntensity, sensor_data.Temperature, 
               sensor_data.Humidity, sensor_data.SoilMoisture, sensor_data.SoilTemperature, 
               sensor_data.LightStatus, sensor_data.SprinklerStatus, sensor_data.ACStatus);
        
        // 一次性发送整个结构体数据
        sendto(socket_fd, &sensor_data, sizeof(sensor_data), 0, (struct sockaddr *)&server_info, len);
        
        // 检查传感器数据并执行自动控制
        check_sensor_data_and_control(&sensor_data);
        
        // 接收云端下发的命令(非阻塞方式,超时1秒)
        fd_set read_fds;
        struct timeval tv;
        int rv;
        
        FD_ZERO(&read_fds);
        FD_SET(socket_fd, &read_fds);
        
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        
        rv = select(socket_fd + 1, &read_fds, NULL, NULL, &tv);
        if (rv == -1) {
            perror("select");
        } else if (rv > 0) {
            // 有数据可读
            char recv_buffer[256];
            struct sockaddr_in from_addr;
            socklen_t from_len = sizeof(from_addr);
            int recv_len = recvfrom(socket_fd, recv_buffer, sizeof(recv_buffer) - 1, 0, (struct sockaddr *)&from_addr, &from_len);
            if (recv_len > 0) {
                recv_buffer[recv_len] = '\0';
                printf("[UDP] 收到命令：%s\n", recv_buffer);
                printf("[UDP] 命令来源：%s:%d\n", inet_ntoa(from_addr.sin_addr), ntohs(from_addr.sin_port));
                
                // 解析JSON命令
                cJSON *root = cJSON_Parse(recv_buffer);
                if (root != NULL) {
                    // 检查命令类型
                    cJSON *typeItem = cJSON_GetObjectItem(root, "type");
                    if (typeItem != NULL && typeItem->type == cJSON_String && strcmp(typeItem->valuestring, "PROPERTY") == 0) {
                        // 获取属性名称和值
                        cJSON *nameItem = cJSON_GetObjectItem(root, "name");
                        cJSON *valueItem = cJSON_GetObjectItem(root, "value");
                        
                        if (nameItem != NULL && nameItem->type == cJSON_String && valueItem != NULL && valueItem->type == cJSON_Number) {
                            const char *propertyName = nameItem->valuestring;
                            double propertyValue = valueItem->valuedouble;
                            
                            // 根据属性名称更新对应的传感器数据
                            if (strcmp(propertyName, "光照强度") == 0) {
                                sensor_data.LightIntensity = (int)propertyValue;
                                printf("[UDP] 更新光照强度为：%d\n", sensor_data.LightIntensity);
                                // 更新UI
                                if (ui_Label8 != NULL) {
                                    UIUpdateParams *updateParams = (UIUpdateParams *)malloc(sizeof(UIUpdateParams));
                                    if (updateParams != NULL) {
                                        updateParams->label = ui_Label8;
                                        sprintf(updateParams->text, "%d", sensor_data.LightIntensity);
                                        lv_async_call(async_update_label, updateParams);
                                    }
                                }
                            } else if (strcmp(propertyName, "CO2浓度") == 0) {
                                sensor_data.CO2Concentration = (int)propertyValue;
                                printf("[UDP] 更新CO2浓度为：%d\n", sensor_data.CO2Concentration);
                                // 更新UI
                                if (ui_Label6 != NULL) {
                                    UIUpdateParams *updateParams = (UIUpdateParams *)malloc(sizeof(UIUpdateParams));
                                    if (updateParams != NULL) {
                                        updateParams->label = ui_Label6;
                                        sprintf(updateParams->text, "%d", sensor_data.CO2Concentration);
                                        lv_async_call(async_update_label, updateParams);
                                    }
                                }
                            } else if (strcmp(propertyName, "土壤温度") == 0) {
                                sensor_data.SoilTemperature = (int)propertyValue;
                                printf("[UDP] 更新土壤温度为：%d\n", sensor_data.SoilTemperature);
                                // 更新UI
                                if (ui_Label10 != NULL) {
                                    UIUpdateParams *updateParams = (UIUpdateParams *)malloc(sizeof(UIUpdateParams));
                                    if (updateParams != NULL) {
                                        updateParams->label = ui_Label10;
                                        sprintf(updateParams->text, "%d", sensor_data.SoilTemperature);
                                        lv_async_call(async_update_label, updateParams);
                                    }
                                }
                            } else if (strcmp(propertyName, "土壤湿度") == 0) {
                                // 注意：结构体中是SoilMoisture(土壤水分),而命令中是土壤湿度
                                sensor_data.SoilMoisture = (int)propertyValue;
                                printf("[UDP] 更新土壤湿度为：%d\n", sensor_data.SoilMoisture);
                                // 更新UI
                                if (ui_Label12 != NULL) {
                                    UIUpdateParams *updateParams = (UIUpdateParams *)malloc(sizeof(UIUpdateParams));
                                    if (updateParams != NULL) {
                                        updateParams->label = ui_Label12;
                                        sprintf(updateParams->text, "%d", sensor_data.SoilMoisture);
                                        lv_async_call(async_update_label, updateParams);
                                    }
                                }
                            } else if (strcmp(propertyName, "温度") == 0) {
                                sensor_data.Temperature = (float)propertyValue;
                                printf("[UDP] 更新温度为：%.1f\n", sensor_data.Temperature);
                                // 更新UI
                                if (ui_Temperature != NULL) {
                                    UIUpdateParams *updateParams = (UIUpdateParams *)malloc(sizeof(UIUpdateParams));
                                    if (updateParams != NULL) {
                                        updateParams->label = ui_Temperature;
                                        sprintf(updateParams->text, "%.1f", sensor_data.Temperature);
                                        lv_async_call(async_update_label, updateParams);
                                    }
                                }
                            } else if (strcmp(propertyName, "湿度") == 0) {
                                sensor_data.Humidity = (int)propertyValue;
                                printf("[UDP] 更新湿度为：%d\n", sensor_data.Humidity);
                                // 更新UI
                                if (ui_Label4 != NULL) {
                                    UIUpdateParams *updateParams = (UIUpdateParams *)malloc(sizeof(UIUpdateParams));
                                    if (updateParams != NULL) {
                                        updateParams->label = ui_Label4;
                                        sprintf(updateParams->text, "%d", sensor_data.Humidity);
                                        lv_async_call(async_update_label, updateParams);
                                    }
                                }
                            } else if (strcmp(propertyName, "照明状态") == 0) {
                                sensor_data.LightStatus = (int)propertyValue;
                                printf("[UDP] 更新照明状态为：%d\n", sensor_data.LightStatus);
                                // 控制3号LED灯
                                control_led(3, sensor_data.LightStatus);
                                // 更新UI开关状态
                                if (ui_Switch3 != NULL) {
                                    SwitchUpdateParams *light_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
                                    if (light_switch_params != NULL) {
                                        light_switch_params->switch_obj = ui_Switch3;
                                        light_switch_params->state = (sensor_data.LightStatus == 1);
                                        lv_async_call(async_update_switch, light_switch_params);
                                    }
                                }
                            } else if (strcmp(propertyName, "喷淋状态") == 0) {
                                sensor_data.SprinklerStatus = (int)propertyValue;
                                printf("[UDP] 更新喷淋状态为：%d\n", sensor_data.SprinklerStatus);
                                // 控制4号LED灯
                                control_led(4, sensor_data.SprinklerStatus);
                                // 更新UI开关状态
                                if (ui_Switch4 != NULL) {
                                    SwitchUpdateParams *sprinkler_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
                                    if (sprinkler_switch_params != NULL) {
                                        sprinkler_switch_params->switch_obj = ui_Switch4;
                                        sprinkler_switch_params->state = (sensor_data.SprinklerStatus == 1);
                                        lv_async_call(async_update_switch, sprinkler_switch_params);
                                    }
                                }
                            } else if (strcmp(propertyName, "空调状态") == 0) {
                                sensor_data.ACStatus = (int)propertyValue;
                                printf("[UDP] 更新空调状态为：%d\n", sensor_data.ACStatus);
                                // 控制1号LED灯
                                control_led(1, sensor_data.ACStatus);
                                // 更新UI开关状态
                                if (ui_Switch5 != NULL) {
                                    SwitchUpdateParams *ac_switch_params = (SwitchUpdateParams *)malloc(sizeof(SwitchUpdateParams));
                                    if (ac_switch_params != NULL) {
                                        ac_switch_params->switch_obj = ui_Switch5;
                                        ac_switch_params->state = (sensor_data.ACStatus == 1);
                                        lv_async_call(async_update_switch, ac_switch_params);
                                    }
                                }
                            }
                        }
                    }
                    
                    cJSON_Delete(root);
                }
            }
        }
        
        // 等待10秒
        sleep(10);
    }
    
    close(socket_fd);   // 回收
    pthread_exit(NULL);
    return NULL;
}

int main(void) {
    // 创建UDP客户端线程
    pthread_t udp_thread;
    if (pthread_create(&udp_thread, NULL, udp_client_task, NULL) != 0) {
        perror("pthread_create");
        return -1;
    }
    // 分离线程,使其在结束时自动释放资源
    pthread_detach(udp_thread);
    
    // 创建蜂鸣器控制线程
    pthread_t beep_thread;
    if (pthread_create(&beep_thread, NULL, beep_control_thread, NULL) != 0) {
        perror("pthread_create beep_thread");
        return -1;
    }
    // 分离线程,使其在结束时自动释放资源
    pthread_detach(beep_thread);
    
    // 第一部分 lvgl库的初始化
    lv_init();

    // 第二部分显示初始化
    fbdev_init();
    static lv_color_t buf[DISP_BUF_SIZE]; 
    static lv_disp_draw_buf_t disp_buf;
    lv_disp_draw_buf_init(&disp_buf, buf, NULL, DISP_BUF_SIZE);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.draw_buf   = &disp_buf;
    disp_drv.flush_cb   = fbdev_flush;
    disp_drv.hor_res    = 800;
    disp_drv.ver_res    = 480;
    lv_disp_drv_register(&disp_drv);

    // 第三部分,触摸屏的驱动
    evdev_init();
    static lv_indev_drv_t indev_drv_1;
    lv_indev_drv_init(&indev_drv_1);
    indev_drv_1.type = LV_INDEV_TYPE_POINTER;
    indev_drv_1.read_cb = evdev_read;
    lv_indev_t *mouse_indev = lv_indev_drv_register(&indev_drv_1);

    // 初始化UI界面
    ui_init();
    
    // 初始化随机数生成器
    srand(time(NULL));
    
    // 生成并设置随机的传感器初始值（不超过界限值）
    char buffer[20];
    
    // 光照强度（0-LIGHT_THRESHOLD）
    int light_intensity = rand() % (LIGHT_THRESHOLD + 1);
    if (ui_Label8 != NULL) {
        sprintf(buffer, "%d", light_intensity);
        lv_label_set_text(ui_Label8, buffer);
    }
    
    // CO2浓度（0-CO2_THRESHOLD）
    int co2_concentration = rand() % (CO2_THRESHOLD + 1);
    if (ui_Label6 != NULL) {
        sprintf(buffer, "%d", co2_concentration);
        lv_label_set_text(ui_Label6, buffer);
    }
    
    // 土壤湿度（0-SOIL_HUMIDITY_THRESHOLD）
    int soil_moisture = rand() % (SOIL_HUMIDITY_THRESHOLD + 1);
    if (ui_Label12 != NULL) {
        sprintf(buffer, "%d", soil_moisture);
        lv_label_set_text(ui_Label12, buffer);
    }
    
    // 土壤温度（0-SOIL_TEMP_THRESHOLD）
    int soil_temperature = rand() % ((int)SOIL_TEMP_THRESHOLD + 1);
    if (ui_Label10 != NULL) {
        sprintf(buffer, "%d", soil_temperature);
        lv_label_set_text(ui_Label10, buffer);
    }
    
    // 初始化天气API功能
    weather_api_init();
    
    // 初始化蜂鸣器
    beep_init();

    // 主事件循环
    while(1) {
        lv_timer_handler();
        usleep(5000);
    }

    return 0;
}

/*Set in lv_conf.h as `LV_TICK_CUSTOM_SYS_TIME_EXPR`*/
uint32_t custom_tick_get(void) {
    static uint64_t start_ms = 0;
    if(start_ms == 0) {
        struct timeval tv_start;
        gettimeofday(&tv_start, NULL);
        start_ms = (tv_start.tv_sec * 1000000 + tv_start.tv_usec) / 1000;
    }

    struct timeval tv_now;
    gettimeofday(&tv_now, NULL);
    uint64_t now_ms = (tv_now.tv_sec * 1000000 + tv_now.tv_usec) / 1000;

    return now_ms - start_ms;
}