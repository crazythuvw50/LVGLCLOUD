#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netdb.h>
#include <pthread.h>
#include <sys/time.h>  // 用于struct timeval的定义
#include "lvgl/lvgl.h"
#include "GUI/ui.h"
#include "huaweicloud/cJSON.h"

// 定义天气数据结构体
typedef struct {
    char time[20];
    char weather[20];
    char wind[20];
    char temp[10];
    char humidity[10];
} WeatherData;

// HTTP请求函数，获取天气API数据
char* http_get(const char* host, const char* path) {
    int sockfd;
    struct sockaddr_in serv_addr;
    struct hostent* server;
    char buffer[4096];
    int bytes_sent, bytes_received;
    char* response = NULL;
    int response_size = 0;
    int retry_count = 0;
    int max_retries = 3;
    
    // 重试循环
    while (retry_count < max_retries) {
        // 创建socket
        sockfd = socket(AF_INET, SOCK_STREAM, 0);
        if (sockfd < 0) {
            perror("ERROR opening socket");
            retry_count++;
            if (retry_count < max_retries) {
                printf("%d秒后重试... (%d/%d)\n", retry_count, retry_count+1, max_retries);
                sleep(retry_count);
                continue;
            }
            return NULL;
        }
        
        // 初始化服务器地址结构
        bzero((char *) &serv_addr, sizeof(serv_addr));
        serv_addr.sin_family = AF_INET;
        serv_addr.sin_port = htons(80);
        
        // 尝试解析域名
        printf("正在解析域名 %s...\n", host);
        server = gethostbyname(host);
        if (server != NULL) {
            // 成功解析域名
            printf("域名解析成功，服务器IP地址: %s\n", inet_ntoa(*((struct in_addr *)server->h_addr_list[0])));
            bcopy((char *)server->h_addr_list[0], (char *)&serv_addr.sin_addr.s_addr, server->h_length);
        } else {
            // 域名解析失败，使用直接IP地址
            fprintf(stderr,"ERROR, no such host: %s\n", host);
            fprintf(stderr,"尝试使用直接IP地址: 192.168.103.130\n");
            
            // 使用直接IP地址
            if (inet_aton("192.168.103.130", &serv_addr.sin_addr) == 0) {
                fprintf(stderr,"无法使用直接IP地址\n");
                close(sockfd);
                retry_count++;
                if (retry_count < max_retries) {
                    printf("%d秒后重试... (%d/%d)\n", retry_count, retry_count+1, max_retries);
                    sleep(retry_count);
                    continue;
                }
                return NULL;
            }
        }
        
        // 连接服务器
        printf("正在连接服务器...\n");
        printf("连接地址: %s:%d\n", inet_ntoa(serv_addr.sin_addr), ntohs(serv_addr.sin_port));
        
        // 设置连接超时时间为5秒
        struct timeval timeout;
        timeout.tv_sec = 5;
        timeout.tv_usec = 0;
        
        if (setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) < 0) {
            perror("ERROR setting send timeout");
        }
        
        if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0) {
            perror("ERROR setting receive timeout");
        }
        
        int connect_result = connect(sockfd, (struct sockaddr *) &serv_addr, sizeof(serv_addr));
        if (connect_result < 0) {
            perror("ERROR connecting");
            printf("连接失败原因分析：\n");
            printf("1. 检查服务器是否在线\n");
            printf("2. 检查防火墙是否开放80端口\n");
            printf("3. 检查网络线缆是否连接\n");
            printf("4. 检查IP地址和子网掩码配置\n");
            close(sockfd);
            retry_count++;
            if (retry_count < max_retries) {
                printf("%d秒后重试... (%d/%d)\n", retry_count, retry_count+1, max_retries);
                sleep(retry_count);
                continue;
            }
            return NULL;
        }
        printf("服务器连接成功\n");
        break; // 连接成功，跳出重试循环
    }
    // 构造HTTP请求
    char request[512];
    sprintf(request, "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host);
    printf("发送HTTP请求: %s\n", request);
    
    // 发送HTTP请求
    bytes_sent = write(sockfd, request, strlen(request));
    if (bytes_sent < 0) {
        perror("ERROR writing to socket");
        close(sockfd);
        return NULL;
    }
    
    // 接收HTTP响应
    while ((bytes_received = read(sockfd, buffer, sizeof(buffer) - 1)) > 0) {
        buffer[bytes_received] = '\0';
        
        // 扩展响应缓冲区
        char* new_response = realloc(response, response_size + bytes_received + 1);
        if (new_response == NULL) {
            perror("ERROR reallocating memory");
            free(response);
            close(sockfd);
            return NULL;
        }
        
        response = new_response;
        strcpy(response + response_size, buffer);
        response_size += bytes_received;
    }
    
    if (bytes_received < 0) {
        perror("ERROR reading from socket");
        free(response);
        close(sockfd);
        return NULL;
    }
    
    // 关闭socket
    close(sockfd);
    
    return response;
}

// 解析HTTP响应，提取JSON部分
char* extract_json_from_response(char* response) {
    if (response == NULL) {
        return NULL;
    }
    
    // 查找JSON数据的起始位置
    char* json_start = strchr(response, '{');
    if (json_start == NULL) {
        printf("未找到JSON起始符！原始内容：%s\n", response);
        return NULL;
    }
    
    // 计算JSON数据的长度
    int json_length = strlen(json_start);
    char* json = (char*)malloc(json_length + 1);
    if (json == NULL) {
        return NULL;
    }
    
    // 复制JSON数据
    strcpy(json, json_start);
    
    return json;
}

// 解析JSON数据，提取天气信息
int parse_weather_json(const char* json_str, WeatherData* weather_data) {
    if (json_str == NULL || weather_data == NULL) {
        return -1;
    }
    
    // 解析JSON字符串
    cJSON* root = cJSON_Parse(json_str);
    if (root == NULL) {
        const char* error_ptr = cJSON_GetErrorPtr();
        if (error_ptr != NULL) {
            fprintf(stderr, "JSON解析错误: %s\n", error_ptr);
        }
        return -1;
    }
    
    // 检查是否是错误响应
    cJSON* code = cJSON_GetObjectItem(root, "code");
    if (code != NULL) {
        if ((code->type == cJSON_String && (strcmp(code->valuestring, "-1") == 0 || strcmp(code->valuestring, "-2") == 0)) ||
            (code->type == cJSON_Number && (code->valueint == -1 || code->valueint == -2))) {
            cJSON* text = cJSON_GetObjectItem(root, "text");
            if (text != NULL && text->type == cJSON_String) {
                fprintf(stderr, "API错误: %s\n", text->valuestring);
            }
            cJSON_Delete(root);
            return -1;
        }
    }
    
    // 按照参考代码的结构解析JSON：data -> current
    cJSON* data = cJSON_GetObjectItem(root, "data");
    if (data == NULL) {
        fprintf(stderr, "找不到data字段\n");
        cJSON_Delete(root);
        return -1;
    }
    
    cJSON* current = cJSON_GetObjectItem(data, "current");
    if (current == NULL) {
        fprintf(stderr, "找不到current字段\n");
        cJSON_Delete(root);
        return -1;
    }
    
    // 提取time字段（如果有的话，或者使用当前时间）
    cJSON* time_obj = cJSON_GetObjectItem(current, "time");
    if (time_obj != NULL) {
        if (time_obj->type == cJSON_String) {
            strncpy(weather_data->time, time_obj->valuestring, sizeof(weather_data->time) - 1);
            printf("解析到时间: %s\n", weather_data->time);
        } else if (time_obj->type == cJSON_Number) {
            snprintf(weather_data->time, sizeof(weather_data->time), "%ld", time_obj->valueint);
            printf("解析到时间戳: %s\n", weather_data->time);
        }
    } else {
        // 如果没有time字段，使用当前时间
        time_t now;
        struct tm* local_time;
        time(&now);
        local_time = localtime(&now);
        strftime(weather_data->time, sizeof(weather_data->time), "%Y-%m-%d %H:%M", local_time);
        printf("使用当前时间: %s\n", weather_data->time);
    }
    
    // 提取weather字段
    cJSON* weather = cJSON_GetObjectItem(current, "weather");
    if (weather != NULL && weather->type == cJSON_String) {
        strncpy(weather_data->weather, weather->valuestring, sizeof(weather_data->weather) - 1);
        printf("解析到天气: %s\n", weather_data->weather);
    } else {
        strcpy(weather_data->weather, "未知");
        printf("未解析到天气，使用默认值: %s\n", weather_data->weather);
    }
    
    // 提取wind字段
    cJSON* wind = cJSON_GetObjectItem(current, "wind");
    if (wind != NULL && wind->type == cJSON_String) {
        strncpy(weather_data->wind, wind->valuestring, sizeof(weather_data->wind) - 1);
        printf("解析到风力: %s\n", weather_data->wind);
    } else {
        // 如果没有wind字段，检查是否有air字段（空气质量）
        cJSON* air = cJSON_GetObjectItem(current, "air");
        if (air != NULL && air->type == cJSON_String) {
            strncpy(weather_data->wind, air->valuestring, sizeof(weather_data->wind) - 1);
            printf("解析到空气质量: %s\n", weather_data->wind);
        } else {
            strcpy(weather_data->wind, "未知");
            printf("未解析到风力/空气质量，使用默认值: %s\n", weather_data->wind);
        }
    }
    
    // 提取temp字段
    cJSON* temp = cJSON_GetObjectItem(current, "temp");
    if (temp != NULL) {
        if (temp->type == cJSON_String) {
            strncpy(weather_data->temp, temp->valuestring, sizeof(weather_data->temp) - 1);
            printf("解析到温度: %s\n", weather_data->temp);
        } else if (temp->type == cJSON_Number) {
            snprintf(weather_data->temp, sizeof(weather_data->temp), "%.1f", temp->valuedouble);
            printf("解析到温度: %s\n", weather_data->temp);
        }
    } else {
        strcpy(weather_data->temp, "0.0");
        printf("未解析到温度，使用默认值: %s\n", weather_data->temp);
    }
    
    // 提取humidity字段
    cJSON* humidity = cJSON_GetObjectItem(current, "humidity");
    if (humidity != NULL && humidity->type == cJSON_String) {
        strncpy(weather_data->humidity, humidity->valuestring, sizeof(weather_data->humidity) - 1);
        printf("解析到湿度: %s\n", weather_data->humidity);
    } else {
        strcpy(weather_data->humidity, "0%");
        printf("未解析到湿度，使用默认值: %s\n", weather_data->humidity);
    }
    
    // 释放cJSON对象
    cJSON_Delete(root);
    
    return 0;
}

// 更新GUI标签函数
void update_weather_labels(WeatherData* weather_data) {
    if (weather_data == NULL) {
        printf("天气数据为空，跳过标签更新\n");
        return;
    }
    
    // 更新time标签
    if (ui_time != NULL) {
        if (weather_data->time[0] != '\0') {
            lv_label_set_text(ui_time, weather_data->time);
            printf("更新time标签成功: %s\n", weather_data->time);
        } else {
            printf("time数据为空，跳过更新\n");
        }
    } else {
        printf("ui_time标签指针为NULL，无法更新\n");
    }
    
    // 更新cloud标签
    if (ui_cloud != NULL) {
        if (weather_data->weather[0] != '\0') {
            lv_label_set_text(ui_cloud, weather_data->weather);
            printf("更新cloud标签成功: %s\n", weather_data->weather);
        } else {
            printf("weather数据为空，跳过更新\n");
        }
    } else {
        printf("ui_cloud标签指针为NULL，无法更新\n");
    }
    
    // 更新wind标签
    if (ui_wind != NULL) {
        if (weather_data->wind[0] != '\0') {
            lv_label_set_text(ui_wind, weather_data->wind);
            printf("更新wind标签成功: %s\n", weather_data->wind);
        } else {
            printf("wind数据为空，跳过更新\n");
        }
    } else {
        printf("ui_wind标签指针为NULL，无法更新\n");
    }
    
    // 更新Temperature标签
    if (ui_Temperature != NULL) {
        if (weather_data->temp[0] != '\0') {
            lv_label_set_text(ui_Temperature, weather_data->temp);
            printf("更新Temperature标签成功: %s\n", weather_data->temp);
        } else {
            printf("temp数据为空，跳过更新\n");
        }
    } else {
        printf("ui_Temperature标签指针为NULL，无法更新\n");
    }
    
    // 更新Label4标签（湿度）
    if (ui_Label4 != NULL) {
        if (weather_data->humidity[0] != '\0') {
            lv_label_set_text(ui_Label4, weather_data->humidity);
            printf("更新Label4标签成功: %s\n", weather_data->humidity);
        } else {
            printf("humidity数据为空，跳过更新\n");
        }
    } else {
        printf("ui_Label4标签指针为NULL，无法更新\n");
    }
}

// 天气API任务函数
void* weather_api_task(void* arg) {
    WeatherData weather_data;
    char* response;
    char* json_str;
    
    while (1) {
        // 初始化天气数据
        memset(&weather_data, 0, sizeof(weather_data));
        
        // 发送HTTP GET请求获取天气数据，添加中文武汉地区参数
        printf("正在获取天气数据...\n");
        response = http_get("shanhe.kim", "/api/za/tianqi.php?city=武汉");
        if (response == NULL) {
            printf("获取天气数据失败\n");
            sleep(60); // 失败后等待60秒重试
            continue;
        }
        
        // 提取JSON数据
        json_str = extract_json_from_response(response);
        free(response);
        
        if (json_str == NULL) {
            printf("提取JSON数据失败\n");
            sleep(60); // 失败后等待60秒重试
            continue;
        }
        
        // 解析JSON数据
        printf("获取到的JSON数据: %s\n", json_str);
        if (parse_weather_json(json_str, &weather_data) == 0) {
            // 更新GUI标签
            update_weather_labels(&weather_data);
            printf("天气数据更新成功\n");
        } else {
            printf("解析JSON数据失败\n");
        }
        
        free(json_str);
        
        // 等待5分钟后再次获取天气数据
        sleep(300);
    }
    
    return NULL;
}

// 网络诊断函数，检查网络配置和连接状态
void network_diagnostic(void) {
    printf("=== 网络诊断开始 ===\n");
    
    // 1. 检查设备IP地址配置
    system("ifconfig");
    
    // 2. 测试网关连接
    printf("\n=== 测试网关连接 ===\n");
    system("ping -c 2 192.168.103.1");
    
    // 3. 测试服务器连接
    printf("\n=== 测试服务器192.168.103.130连接 ===\n");
    system("ping -c 2 192.168.103.130");
    
    // 4. 检查路由表
    printf("\n=== 路由表信息 ===\n");
    system("route -n");
    
    printf("\n=== 网络诊断结束 ===\n");
}

// 初始化天气API功能
int weather_api_init(void) {
    pthread_t weather_thread;
    int ret;
    
    // 执行网络诊断
    network_diagnostic();
    
    // 创建天气API线程
    ret = pthread_create(&weather_thread, NULL, weather_api_task, NULL);
    if (ret != 0) {
        perror("创建天气API线程失败");
        return -1;
    }
    
    // 分离线程，使其在结束时自动释放资源
    pthread_detach(weather_thread);
    
    return 0;
}
