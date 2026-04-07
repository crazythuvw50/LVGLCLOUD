#include "stdio.h"
#include "signal.h"

#if defined(WIN32) || defined(WIN64)
#include "windows.h"
#endif

#include "pthread.h"

#include <math.h>
#include "hw_type.h"
#include "iota_init.h"
#include "iota_cfg.h"

#include "LogUtil.h"
#include "JsonUtil.h"
#include "StringUtil.h"
#include "iota_login.h"
#include "iota_datatrans.h"
#include "string.h"
#include "cJSON.h"
#include "sys/types.h"
#include "unistd.h"
#include "iota_error_type.h"
#include <malloc.h>
#include <errno.h>
#include <stdbool.h>

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/* if you want to use syslog,you should do this:
 *
 * #include "syslog.h"
 * #define _SYS_LOG
 *
 * */

int socket_fd = -1;
struct sockaddr_in clinet_info;
socklen_t len;
char* workPath = ".";
char* gatewayId = NULL;

int alarmValue = 0;

char* serverIp_ = "";
int port_ = 1883;

char* username_ = "694d1ef07f2e6c302f43ba0a_crazythuvw50";//deviceId
char* password_ = "yijianyinian1102";

int disconnected_ = 0;

char *subDeviceId = "694d1ef07f2e6c302f43ba0a_crazythuvw50";

int sleepTime = 5000;

void timeSleep(int ms)
{
#if defined(WIN32) || defined(WIN64)
    Sleep(ms);
#else
    usleep(ms * 1000);
#endif
}

// 定义传感器数据结构体（与客户端保持一致）
typedef struct {
    int CO2Concentration;   // CO2浓度（int类型）
    int LightIntensity;     // 光照强度（int类型）
    float Temperature;      // 温度（decimal类型，使用float）
    int Humidity;           // 湿度（int类型）
    int SoilMoisture;       // 土壤水分（int类型）
    int SoilTemperature;    // 土壤温度（int类型）
    bool LightStatus;       // 照明状态（bool类型，false:关闭, true:开启）
    bool SprinklerStatus;   // 喷淋状态（bool类型，false:关闭, true:开启）
    bool ACStatus;          // 空调状态（bool类型，false:关闭, true:开启）
} SensorData;

// 定义传感器界限值（与客户端保持一致）
#define TEMP_THRESHOLD 25.0f
#define HUMIDITY_THRESHOLD 100
#define LIGHT_THRESHOLD 60
#define CO2_THRESHOLD 40
#define SOIL_HUMIDITY_THRESHOLD 100
#define SOIL_TEMP_THRESHOLD 25.0f

// 云端自动控制函数，检查传感器数据并下发命令
void cloud_auto_control(SensorData *sensor_data) {
    int alarm_triggered = 0;
    
    // 检查温度
    if (sensor_data->Temperature > TEMP_THRESHOLD) {
        alarm_triggered = 1;
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: 温度 %.1f 超过界限 %.1f\n", sensor_data->Temperature, TEMP_THRESHOLD);
    }
    
    // 检查湿度
    if (sensor_data->Humidity > HUMIDITY_THRESHOLD) {
        alarm_triggered = 1;
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: 湿度 %d 超过界限 %d\n", sensor_data->Humidity, HUMIDITY_THRESHOLD);
    }
    
    // 检查光照强度
    if (sensor_data->LightIntensity > LIGHT_THRESHOLD) {
        alarm_triggered = 1;
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: 光照强度 %d 超过界限 %d\n", sensor_data->LightIntensity, LIGHT_THRESHOLD);
    }
    
    // 检查CO2浓度
    if (sensor_data->CO2Concentration > CO2_THRESHOLD) {
        alarm_triggered = 1;
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: CO2浓度 %d 超过界限 %d\n", sensor_data->CO2Concentration, CO2_THRESHOLD);
    }
    
    // 检查土壤湿度
    if (sensor_data->SoilMoisture > SOIL_HUMIDITY_THRESHOLD) {
        alarm_triggered = 1;
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: 土壤湿度 %d 超过界限 %d\n", sensor_data->SoilMoisture, SOIL_HUMIDITY_THRESHOLD);
    }
    
    // 检查土壤温度
    if (sensor_data->SoilTemperature > SOIL_TEMP_THRESHOLD) {
        alarm_triggered = 1;
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: 土壤温度 %d 超过界限 %.1f\n", sensor_data->SoilTemperature, SOIL_TEMP_THRESHOLD);
    }
    
    if (alarm_triggered) {
        printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: 有参数超过界限值，触发报警\n");
    }
}

//------------------------------------------------------Test  data report---------------------------------------------------------------------

void Test_messageReport()
{
	int messageId = IOTA_MessageReport(NULL, "data123", "123", "hello");
	if(messageId != 0)
	{
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_messageReport() failed, messageId %d\n", messageId);
	}
}

void Test_propertiesReport()
{
	int serviceNum = 1;//需要上报的service数量
	ST_IOTA_SERVICE_DATA_INFO services[serviceNum];
	SensorData sensor_data;
	
	// 接收整个传感器数据结构体
	int recv_len = recvfrom(socket_fd, &sensor_data, sizeof(sensor_data), 0, (struct sockaddr *)&clinet_info, &len);   // UDP协议专属的接收数据函数
	if (recv_len != sizeof(sensor_data)) {
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_propertiesReport() failed, received %d bytes, expected %d bytes\n", recv_len, sizeof(sensor_data));
		return;
	}

	// 打印接收到的数据
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: Received sensor data - CO2浓度=%d, 光照强度=%d, 温度=%.1f, 湿度=%d, 土壤水分=%d, 土壤温度=%d, 照明状态=%d, 喷淋状态=%d, 空调状态=%d\n", 
		       sensor_data.CO2Concentration, sensor_data.LightIntensity, sensor_data.Temperature, 
		       sensor_data.Humidity, sensor_data.SoilMoisture, sensor_data.SoilTemperature, 
		       sensor_data.LightStatus, sensor_data.SprinklerStatus, sensor_data.ACStatus);

	// 检查传感器数据并执行云端自动控制
	cloud_auto_control(&sensor_data);

	cJSON *root;
	root = cJSON_CreateObject();
	// 从传感器数据结构体中获取各个参数并设置到JSON对象中
	cJSON_AddNumberToObject(root, "温度", (int)sensor_data.Temperature);
	cJSON_AddNumberToObject(root, "湿度", sensor_data.Humidity);
	cJSON_AddNumberToObject(root, "土壤水分", sensor_data.SoilMoisture);
	cJSON_AddNumberToObject(root, "土壤温度", sensor_data.SoilTemperature);
	cJSON_AddNumberToObject(root, "CO2浓度", sensor_data.CO2Concentration);
	cJSON_AddNumberToObject(root, "光照强度", sensor_data.LightIntensity);
	cJSON_AddBoolToObject(root, "照明状态", sensor_data.LightStatus);
	cJSON_AddBoolToObject(root, "喷淋状态", sensor_data.SprinklerStatus);
	cJSON_AddBoolToObject(root, "空调状态", sensor_data.ACStatus);
	
	
	
	char *payload;
	payload = cJSON_Print(root);
	cJSON_Delete(root);

	services[0].event_time = getEventTimeStamp(); //if event_time is set to NULL, the time will be the iot-platform's time.
	services[0].service_id = "smokeDetector";
	services[0].properties = payload;

	int messageId = IOTA_PropertiesReport(services, serviceNum);
	if(messageId != 0)
	{
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_batchPropertiesReport() failed, messageId %d\n", messageId);
	}
	free(payload);
}

void Test_batchPropertiesReport()
{
	int deviceNum = 1;      //Ҫ�ϱ������豸�ĸ���
	ST_IOTA_DEVICE_DATA_INFO devices[deviceNum]; //���豸Ҫ�ϱ��Ľṹ������
	int serviceList[deviceNum];  //��Ӧ�洢ÿ�����豸Ҫ�ϱ��ķ������
    serviceList[0] = 2;       //���豸һҪ�ϱ���������
//	serviceList[1] = 1;		  //���豸��Ҫ�ϱ�һ������


    char *device1_service1 = "{\"Load\":\"1\",\"ImbA_strVal\":\"3\"}"; //service1Ҫ�ϱ����������ݣ�������json��ʽ

    char *device1_service2 = "{\"PhV_phsA\":\"2\",\"PhV_phsB\":\"4\"}";//service2Ҫ�ϱ����������ݣ�������json��ʽ

	devices[0].device_id = subDeviceId;
	devices[0].services[0].event_time = getEventTimeStamp();
	devices[0].services[0].service_id = "parameter";
	devices[0].services[0].properties = device1_service1;


	devices[0].services[1].event_time = getEventTimeStamp();
	devices[0].services[1].service_id = "analog";
	devices[0].services[1].properties = device1_service2;



//	char *device2_service1 = "{\"AA\":\"2\",\"BB\":\"4\"}";
//	devices[1].device_id = "subDevices22222";
//	devices[1].services[0].event_time = "d2s1";
//	devices[1].services[0].service_id = "device2_service11111111";
//	devices[1].services[0].properties = device2_service1;


	int messageId = IOTA_BatchPropertiesReport(devices, deviceNum, serviceList);
	if(messageId != 0)
	{
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_batchPropertiesReport() failed, messageId %d\n", messageId);
	}

}

void Test_commandResponse(char *requestId)
{
	char *pcCommandRespense = "{\"cmdRsp\":\"success\"}";  //just test response

	int result_code = 0;
	char *response_name = NULL;

	int messageId = IOTA_CommandResponse(requestId, result_code, response_name, pcCommandRespense);
	if(messageId != 0)
	{
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_commandResponse() failed, messageId %d\n", messageId);
	}

}

void Test_propSetResponse(char *requestId)
{
	int messageId = IOTA_PropertiesSetResponse(requestId, 0, "success");
	if(messageId != 0)
	{
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_propSetResponse() failed, messageId %d\n", messageId);
	}

}

void Test_propGetResponse(char *requestId)
{
	int serviceNum = 2;
	ST_IOTA_SERVICE_DATA_INFO serviceProp[serviceNum];

	char *property = "{\"Load\":\"5\",\"ImbA_strVal\":\"6\"}";

	serviceProp[0].event_time = getEventTimeStamp();
	serviceProp[0].service_id = "parameter";
	serviceProp[0].properties = property;

	char *property2 = "{\"PhV_phsA\":\"2\",\"PhV_phsB\":\"4\"}";

	serviceProp[1].event_time = getEventTimeStamp();
	serviceProp[1].service_id = "analog";
	serviceProp[1].properties = property2;

	int messageId = IOTA_PropertiesGetResponse(requestId, serviceProp, serviceNum);
	if(messageId != 0)
	{
		printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: Test_propGetResponse() failed, messageId %d\n", messageId);
	}
}

//--------------------------------------------------------------------------------------------------------------------------------------------------

void handleAuthSuccess(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleConnectSuccess(), login success\n");
    disconnected_ = 0;
}

void handleAuthFailure(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleConnectFailure() error, messageId %d, code %d, messsage %s\n", messageId, code, message);
    //judge if the network is available etc. and login again
    //...
    printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleConnectFailure() login again\n");
    int ret = IOTA_Connect();
    if (ret != 0)
    {
        printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleConnectionLost() error, login again failed, result %d\n", ret);
    }
}

void handleConnectionLost(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_WARNING, "AgentLiteDemo: handleConnectionLost() warning, messageId, code %d, messsage %s\n",messageId, code, message);
    //judge if the network is available etc. and login again
    //...
    int ret = IOTA_Connect();
    if (ret != 0)
    {
        printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleConnectionLost() error, login again failed, result %d\n", ret);
    }
}

void handleDisAuthSuccess(void* context, int messageId, int code, char *message)
{
    disconnected_ = 1;

    printf("AgentLiteDemo: handleLogoutSuccess, login again\n");
    printf("AgentLiteDemo: handleDisAuthSuccess(), messageId %d, code %d, messsage %s\n", messageId, code, message);
}

void handleDisAuthFailure(void* context, int messageId, int code, char *message)
{
    printf("AgentLiteDemo: handleLogoutFailure, login again\n");
    int ret = IOTA_Connect();
    if (ret != 0)
    {
        printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleConnectionLost() error, login again failed, result %d\n", ret);
    }
    printf("AgentLiteDemo: handleDisAuthFailure(), messageId %d, code %d, messsage %s\n", messageId, code, message);
}

void handleSubscribesuccess(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleSubscribesuccess() messageId %d\n", messageId);
}

void handleSubscribeFailure(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_WARNING, "AgentLiteDemo: handleSubscribeFailure() warning, messageId %d, code %d, messsage %s\n", messageId, code, message);
}

void handlePublishSuccess(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePublishSuccess() messageId %d\n", messageId);
}

void handlePublishFailure(void* context, int messageId, int code, char *message)
{
    printfLog(EN_LOG_LEVEL_WARNING, "AgentLiteDemo: handlePublishFailure() warning, messageId %d, code %d, messsage %s\n", messageId, code, message);
}

//-------------------------------------------handle  message   arrived------------------------------------------------------------------------------

void handleMessageDown(void* context, int messageId, int code, char *message)
{
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleMessageDown(), messageId %d, code %d, messsage %s\n", messageId, code, message);

	cJSON * root =  cJSON_Parse(message);  //Convert string to JSON

	cJSON* contentItem = cJSON_GetObjectItem(root, "content");
	char* content = contentItem != NULL && contentItem->type == cJSON_String ? contentItem->valuestring : "-1";     //get value of content
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleMessageDown(), content %s\n", content);

	cJSON* deviceIdItem = cJSON_GetObjectItem(root, "object_device_id");
	char* object_device_id = deviceIdItem != NULL && deviceIdItem->type == cJSON_String ? deviceIdItem->valuestring : "-1";     //get value of object_device_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleMessageDown(), object_device_id %s\n", object_device_id);

	cJSON* nameItem = cJSON_GetObjectItem(root, "name");
	char* name = nameItem != NULL && nameItem->type == cJSON_String ? nameItem->valuestring : "-1";     //get value of name
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleMessageDown(), name %s\n", name);

	cJSON* idItem = cJSON_GetObjectItem(root, "id");
	char* id = idItem != NULL && idItem->type == cJSON_String ? idItem->valuestring : "-1";        //get value of id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleMessageDown(), id %s\n", id);

	cJSON_Delete(root);

}

void handleCommandRequest(void* context, int messageId, int code, char *message, char *requestId)
{
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), messageId %d, code %d, messsage %s, requestId %s\n", messageId, code, message, requestId);

	cJSON * root =  cJSON_Parse(message);  //Convert string to JSON

	cJSON* deviceIdItem = cJSON_GetObjectItem(root, "object_device_id");
	char* object_device_id = deviceIdItem != NULL && deviceIdItem->type == cJSON_String ? deviceIdItem->valuestring : "-1";     //get value of object_device_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), object_device_id %s\n", object_device_id);

	cJSON* serviceIdItem = cJSON_GetObjectItem(root, "service_id");
	char* service_id = serviceIdItem != NULL && serviceIdItem->type == cJSON_String ? serviceIdItem->valuestring : "-1";     //get value of service_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), content %s\n", service_id);

	cJSON* commandNameItem = cJSON_GetObjectItem(root, "command_name");
	char* command_name = commandNameItem != NULL && commandNameItem->type == cJSON_String ? commandNameItem->valuestring : "-1";     //get value of command_name
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), name %s\n", command_name);

	cJSON* paras = cJSON_GetObjectItem(root, "paras");       //get value of data
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), id %s\n", paras);

	if (paras)
	{
		// 检查客户端地址是否已初始化（确保先收到过传感器数据）
		if (clinet_info.sin_addr.s_addr == 0 || clinet_info.sin_port == 0)
		{
			printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), client address not initialized yet. Please ensure sensor data is received first.");
			// 使用break而不是continue，因为我们在if语句块中而不是循环中
			goto cleanup;
		}
		
		// 根据命令名称处理不同的参数
		if (strcmp(command_name, "光照强度") == 0)
		{
			cJSON* lightValueItem = cJSON_GetObjectItem(paras, "光照强度");
			int lightValue = lightValueItem != NULL && lightValueItem->type == cJSON_Number ? lightValueItem->valueint : 0;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 光照强度 value %d\n", lightValue);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "光照强度");
				cJSON_AddNumberToObject(jsonCommand, "value", lightValue);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 光照强度 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send 光照强度 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else if (strcmp(command_name, "CO2浓度") == 0)
		{
			cJSON* co2ValueItem = cJSON_GetObjectItem(paras, "CO2浓度");
			int co2Value = co2ValueItem != NULL && co2ValueItem->type == cJSON_Number ? co2ValueItem->valueint : 0;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), CO2浓度 value %d\n", co2Value);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "CO2浓度");
				cJSON_AddNumberToObject(jsonCommand, "value", co2Value);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), CO2浓度 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send CO2浓度 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else if (strcmp(command_name, "土壤温度") == 0)
		{
			cJSON* soilTempValueItem = cJSON_GetObjectItem(paras, "土壤温度");
			int soilTempValue = soilTempValueItem != NULL && soilTempValueItem->type == cJSON_Number ? soilTempValueItem->valueint : 0;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 土壤温度 value %d\n", soilTempValue);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "土壤温度");
				cJSON_AddNumberToObject(jsonCommand, "value", soilTempValue);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 土壤温度 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send 土壤温度 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else if (strcmp(command_name, "土壤湿度") == 0)
		{
			cJSON* soilHumValueItem = cJSON_GetObjectItem(paras, "土壤湿度");
			int soilHumValue = soilHumValueItem != NULL && soilHumValueItem->type == cJSON_Number ? soilHumValueItem->valueint : 0;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 土壤湿度 value %d\n", soilHumValue);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "土壤湿度");
				cJSON_AddNumberToObject(jsonCommand, "value", soilHumValue);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 土壤湿度 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send 土壤湿度 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else if (strcmp(command_name, "照明状态") == 0)
		{
			cJSON* lightStatusItem = cJSON_GetObjectItem(paras, "照明状态");
			bool lightStatus = lightStatusItem != NULL && (lightStatusItem->type == cJSON_True || lightStatusItem->type == cJSON_Number && lightStatusItem->valueint != 0) ? true : false;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 照明状态 value %d\n", lightStatus);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "照明状态");
				cJSON_AddNumberToObject(jsonCommand, "value", lightStatus);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 照明状态 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send 照明状态 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else if (strcmp(command_name, "喷淋状态") == 0)
		{
			cJSON* sprinklerStatusItem = cJSON_GetObjectItem(paras, "喷淋状态");
			bool sprinklerStatus = sprinklerStatusItem != NULL && (sprinklerStatusItem->type == cJSON_True || sprinklerStatusItem->type == cJSON_Number && sprinklerStatusItem->valueint != 0) ? true : false;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 喷淋状态 value %d\n", sprinklerStatus);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "喷淋状态");
				cJSON_AddNumberToObject(jsonCommand, "value", sprinklerStatus);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 喷淋状态 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send 喷淋状态 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else if (strcmp(command_name, "空调状态") == 0)
		{
			cJSON* acStatusItem = cJSON_GetObjectItem(paras, "空调状态");
			bool acStatus = acStatusItem != NULL && (acStatusItem->type == cJSON_True || acStatusItem->type == cJSON_Number && acStatusItem->valueint != 0) ? true : false;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 空调状态 value %d\n", acStatus);
			
			// 发送指令到UDP客户端
			if (socket_fd != -1)
			{
				// 构造JSON格式的指令包
				cJSON* jsonCommand = cJSON_CreateObject();
				cJSON_AddStringToObject(jsonCommand, "type", "PROPERTY");
				cJSON_AddStringToObject(jsonCommand, "name", "空调状态");
				cJSON_AddNumberToObject(jsonCommand, "value", acStatus);
				
				char* commandBuffer = cJSON_PrintUnformatted(jsonCommand);
				
				if (commandBuffer != NULL)
					{
						// 打印发送的命令内容和客户端地址信息
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sending command to client %s:%d\n", 
								inet_ntoa(clinet_info.sin_addr), ntohs(clinet_info.sin_port));
						printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), command content: %s\n", commandBuffer);
						
						if (sendto(socket_fd, commandBuffer, strlen(commandBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1)
						{
							printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), 空调状态 command sent successfully\n");
						}
						else
						{
							printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: handleCommandRequest(), failed to send 空调状态 command: %d\n", errno);
						}
						free(commandBuffer);
					}
				
				cJSON_Delete(jsonCommand);
			}
		}
		else
		{
			// 保留原有的sleepTime处理逻辑，作为默认处理
			cJSON* sleepTimeItem = cJSON_GetObjectItem(paras, "value");
			sleepTime = sleepTimeItem != NULL && sleepTimeItem->type == cJSON_Number ? sleepTimeItem->valueint * 1000 : 1000;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleCommandRequest(), sleepTime %d\n", sleepTime);
		}
	}

cleanup:
	Test_commandResponse(requestId);     //command reponse

	cJSON_Delete(root);

}

void handlePropertiesSet(void* context, int messageId, int code, char *message, char *requestId)
{
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), messageId %d, code %d, messsage %s, requestId %s\n", messageId, code, message, requestId);

	cJSON * root =  cJSON_Parse(message);  //Convert string to JSON

	cJSON* deviceIdItem = cJSON_GetObjectItem(root, "object_device_id");
	char* object_device_id = deviceIdItem != NULL && deviceIdItem->type == cJSON_String ? deviceIdItem->valuestring : "-1";     //get value of object_device_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), object_device_id %s\n", object_device_id);

	cJSON* services = cJSON_GetObjectItem(root, "services");                            //get  services array
  	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), services %s\n", services);

	int dataSize = cJSON_GetArraySize(services);                                            //get length of services array
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), dataSize %d\n", dataSize);


	if (dataSize > 0)
	{
		cJSON* service = cJSON_GetArrayItem(services, 0);                //only get the first one to demonstrate
		printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleSubDeviceMessageDown(), service %s\n", service);
		if (service)
		{
			cJSON* serviceIdItem = cJSON_GetObjectItem(service, "service_id");
			char *service_id = serviceIdItem != NULL && serviceIdItem->type == cJSON_String ? serviceIdItem->valuestring : NULL;

			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), service_id %s\n", service_id);

			cJSON* properties = cJSON_GetObjectItem(service, "properties");

			cJSON* alarmItem = cJSON_GetObjectItem(properties, "alarm");
			alarmValue = alarmItem != NULL && alarmItem->type == cJSON_Number ? alarmItem->valueint : -1;
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), alarmValue %d\n", alarmValue);
			
			// 发送属性设置到UDP客户端
				if (socket_fd != -1)
				{
					// 构造属性设置消息
					char propBuffer[200];
					
					// 发送各个属性，直接使用默认值处理不存在的键
					{
						// 构造JSON格式的属性设置
						cJSON* jsonProp = cJSON_CreateObject();
						cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
						cJSON_AddStringToObject(jsonProp, "name", "alarm");
						cJSON_AddNumberToObject(jsonProp, "value", alarmValue);
						 
						char* propBuffer = cJSON_Print(jsonProp);
						if (propBuffer != NULL) {
							if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
								printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), alarm property set to %d sent successfully\n", alarmValue);
							}
							free(propBuffer);
						}
						cJSON_Delete(jsonProp);
					}
					
					{
						cJSON* tempItem = cJSON_GetObjectItem(properties, "温度");
				int tempValue = tempItem != NULL && tempItem->type == cJSON_Number ? tempItem->valueint : -1;
						if (tempValue != -1) {
							// 构造JSON格式的属性设置
							cJSON* jsonProp = cJSON_CreateObject();
							cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
							cJSON_AddStringToObject(jsonProp, "name", "温度");
							cJSON_AddNumberToObject(jsonProp, "value", tempValue);
							 
							char* propBuffer = cJSON_PrintUnformatted(jsonProp);
							if (propBuffer != NULL) {
								if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
									printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), 温度 property set to %d sent successfully\n", tempValue);
								}
								free(propBuffer);
							}
							cJSON_Delete(jsonProp);
						}
					}
					
					{
						cJSON* humItem = cJSON_GetObjectItem(properties, "湿度");
				int humValue = humItem != NULL && humItem->type == cJSON_Number ? humItem->valueint : -1;
						if (humValue != -1) {
							// 构造JSON格式的属性设置
							cJSON* jsonProp = cJSON_CreateObject();
							cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
							cJSON_AddStringToObject(jsonProp, "name", "湿度");
							cJSON_AddNumberToObject(jsonProp, "value", humValue);
							 
							char* propBuffer = cJSON_PrintUnformatted(jsonProp);
							if (propBuffer != NULL) {
								if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
									printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), 湿度 property set to %d sent successfully\n", humValue);
								}
								free(propBuffer);
							}
							cJSON_Delete(jsonProp);
						}
					}
					
					{
						cJSON* soilMoistItem = cJSON_GetObjectItem(properties, "土壤水分");
				int soilMoistValue = soilMoistItem != NULL && soilMoistItem->type == cJSON_Number ? soilMoistItem->valueint : -1;
						if (soilMoistValue != -1) {
							// 构造JSON格式的属性设置
							cJSON* jsonProp = cJSON_CreateObject();
							cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
							cJSON_AddStringToObject(jsonProp, "name", "土壤水分");
							cJSON_AddNumberToObject(jsonProp, "value", soilMoistValue);
							 
							char* propBuffer = cJSON_PrintUnformatted(jsonProp);
							if (propBuffer != NULL) {
								if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
									printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), 土壤水分 property set to %d sent successfully\n", soilMoistValue);
								}
								free(propBuffer);
							}
							cJSON_Delete(jsonProp);
						}
					}
					
					{
						cJSON* soilTempItem = cJSON_GetObjectItem(properties, "土壤温度");
				int soilTempValue = soilTempItem != NULL && soilTempItem->type == cJSON_Number ? soilTempItem->valueint : -1;
						if (soilTempValue != -1) {
							// 构造JSON格式的属性设置
							cJSON* jsonProp = cJSON_CreateObject();
							cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
							cJSON_AddStringToObject(jsonProp, "name", "土壤温度");
							cJSON_AddNumberToObject(jsonProp, "value", soilTempValue);
							 
							char* propBuffer = cJSON_PrintUnformatted(jsonProp);
							if (propBuffer != NULL) {
								if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
									printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), 土壤温度 property set to %d sent successfully\n", soilTempValue);
								}
								free(propBuffer);
							}
							cJSON_Delete(jsonProp);
						}
					}
					
					{
						cJSON* co2Item = cJSON_GetObjectItem(properties, "CO2浓度");
				int co2Value = co2Item != NULL && co2Item->type == cJSON_Number ? co2Item->valueint : -1;
						if (co2Value != -1) {
							// 构造JSON格式的属性设置
							cJSON* jsonProp = cJSON_CreateObject();
							cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
							cJSON_AddStringToObject(jsonProp, "name", "CO2浓度");
							cJSON_AddNumberToObject(jsonProp, "value", co2Value);
							 
							char* propBuffer = cJSON_PrintUnformatted(jsonProp);
							if (propBuffer != NULL) {
								if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
									printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), CO2浓度 property set to %d sent successfully\n", co2Value);
								}
								free(propBuffer);
							}
							cJSON_Delete(jsonProp);
						}
					}
					
					{
						cJSON* lightItem = cJSON_GetObjectItem(properties, "光照强度");
				int lightValue = lightItem != NULL && lightItem->type == cJSON_Number ? lightItem->valueint : -1;
						if (lightValue != -1) {
							// 构造JSON格式的属性设置
							cJSON* jsonProp = cJSON_CreateObject();
							cJSON_AddStringToObject(jsonProp, "type", "PROPERTY");
							cJSON_AddStringToObject(jsonProp, "name", "光照强度");
							cJSON_AddNumberToObject(jsonProp, "value", lightValue);
							 
							char* propBuffer = cJSON_PrintUnformatted(jsonProp);
							if (propBuffer != NULL) {
								if (sendto(socket_fd, propBuffer, strlen(propBuffer), 0, (struct sockaddr *)&clinet_info, len) != -1) {
									printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesSet(), 光照强度 property set to %d sent successfully\n", lightValue);
								}
								free(propBuffer);
							}
							cJSON_Delete(jsonProp);
						}
					}
				}
		}
	}

	Test_propSetResponse(requestId);  //command response

	cJSON_Delete(root);
}

void handlePropertiesGet(void* context, int messageId, int code, char *message, char *requestId)
{
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesGet(), messageId %d, code %d, messsage %s, requestId %s\n", messageId, code, message, requestId);

	cJSON * root =  cJSON_Parse(message);

	cJSON* object_device_id_obj = cJSON_GetObjectItem(root, "object_device_id");
	char* object_device_id = object_device_id_obj != NULL && object_device_id_obj->type == cJSON_String ? object_device_id_obj->valuestring : "-1";     //get value of object_device_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesGet(), object_device_id %s\n", object_device_id);

	cJSON* service_id_obj = cJSON_GetObjectItem(root, "service_id");
	char* service_id = service_id_obj != NULL && service_id_obj->type == cJSON_String ? service_id_obj->valuestring : "-1";     //get value of service_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handlePropertiesGet(), service_id %s\n", service_id);

	Test_propGetResponse(requestId);  //command response

	cJSON_Delete(root);
}

void handleDeviceProGetResp(void* context, int messageId, int code, char *message, char *requestId)
{
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleDeviceProGetResp(), messageId %d, code %d, messsage %s, requestId %s\n", messageId, code, message, requestId);
	//start to reponse  command  by the topic  of $oc/devices/{device_id}/sys/commands/response/request_id={request_id}
}


void handleEventsDown(void* context, int messageId, int code, char *message)
{
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleSubDeviceMessageDown(), messageId %d, code %d, messsage %s\n", messageId, code, message);


	// the demo of how to get the parameter
	cJSON * root =  cJSON_Parse(message);

	cJSON* object_device_id_obj = cJSON_GetObjectItem(root, "object_device_id");
	char* object_device_id = object_device_id_obj != NULL && object_device_id_obj->type == cJSON_String ? object_device_id_obj->valuestring : "-1";           //get value of object_device_id
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), object_device_id %s\n", object_device_id);

	cJSON* service = cJSON_GetObjectItem(root, "services");                                 //get object of services
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), services %s\n", service);

	int dataSize = cJSON_GetArraySize(service);                                                 //get size of services
	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), dataSize %d\n", dataSize);

	if (dataSize > 0)
	{
		cJSON* serviceEvent = cJSON_GetArrayItem(service, 0);                              //get object of ServiceEvent
		printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), serviceEvent %s\n", serviceEvent);
		if (serviceEvent)
		{
			cJSON* service_id_obj = cJSON_GetObjectItem(serviceEvent, "service_id");
	char * service_id = service_id_obj != NULL && service_id_obj->type == cJSON_String ? service_id_obj->valuestring : NULL;    //get value of service_id
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), service_id %s\n", service_id);

			char *event_type = NULL; //To determine whether to add or delete a sub device
			cJSON* event_type_obj = cJSON_GetObjectItem(serviceEvent, "event_type");
	event_type = event_type_obj != NULL && event_type_obj->type == cJSON_String ? event_type_obj->valuestring : NULL;    //get value of event_type
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), event_type %s\n", event_type);

			cJSON* event_time_obj = cJSON_GetObjectItem(serviceEvent, "event_time");
	char * event_time = event_time_obj != NULL && event_time_obj->type == cJSON_String ? event_time_obj->valuestring : NULL;    //get value of event_time
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), event_time %s\n", event_time);

			cJSON* paras = cJSON_GetObjectItem(serviceEvent, "paras");                              //get object of paras
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), paras %s\n", paras);

			cJSON* devices = cJSON_GetObjectItem(paras, "devices");                                 //get object of devices
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), devices %s\n", devices);

			cJSON* version_obj = cJSON_GetObjectItem(paras, "version");
	int version = version_obj != NULL && version_obj->type == cJSON_Number ? version_obj->valueint : -1;                             //get value of version
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), version %d\n", version);

			int devicesSize = cJSON_GetArraySize(devices);                                                 //get size of devicesSize
			printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), devicesSize %d\n", devicesSize);

			if (devicesSize > 0)
			{
				cJSON* deviceInfo = cJSON_GetArrayItem(devices, 0);                                 //get object of deviceInfo
				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), deviceInfo %s\n", deviceInfo);

				cJSON* parent_device_id_obj = cJSON_GetObjectItem(serviceEvent, "parent_device_id");
	char * parent_device_id = parent_device_id_obj != NULL && parent_device_id_obj->type == cJSON_String ? parent_device_id_obj->valuestring : NULL;    //get value of parent_device_id
				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), parent_device_id %s\n", parent_device_id);

				cJSON* node_id_obj = cJSON_GetObjectItem(serviceEvent, "node_id");
	char * node_id = node_id_obj != NULL && node_id_obj->type == cJSON_String ? node_id_obj->valuestring : NULL;    //get value of node_id
				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), node_id %s\n", node_id);

				cJSON* device_id_obj = cJSON_GetObjectItem(serviceEvent, "device_id");
	subDeviceId = device_id_obj != NULL && device_id_obj->type == cJSON_String ? device_id_obj->valuestring : NULL;    //get value of device_id
				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), device_id %s\n", subDeviceId);

                if (!strcmp(event_type, "add_sub_device_notify"))          //add a sub device
                {
    				cJSON* name_obj = cJSON_GetObjectItem(serviceEvent, "name");
	char * name = name_obj != NULL && name_obj->type == cJSON_String ? name_obj->valuestring : NULL;    //get value of name
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), name %s\n", name);
    				cJSON* description_obj = cJSON_GetObjectItem(serviceEvent, "description");
	char * description = description_obj != NULL && description_obj->type == cJSON_String ? description_obj->valuestring : NULL;    //get value of description
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), description %s\n", description);

    				cJSON* manufacturer_id_obj = cJSON_GetObjectItem(serviceEvent, "manufacturer_id");
	char * manufacturer_id = manufacturer_id_obj != NULL && manufacturer_id_obj->type == cJSON_String ? manufacturer_id_obj->valuestring : NULL;    //get value of manufacturer_id
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), manufacturer_id %s\n", manufacturer_id);

    				cJSON* model_obj = cJSON_GetObjectItem(serviceEvent, "model");
	char * model = model_obj != NULL && model_obj->type == cJSON_String ? model_obj->valuestring : NULL;    //get value of model
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), model %s\n", model);

    				cJSON* product_id_obj = cJSON_GetObjectItem(serviceEvent, "product_id");
	char * product_id = product_id_obj != NULL && product_id_obj->type == cJSON_String ? product_id_obj->valuestring : NULL;    //get value of product_id
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), product_id %s\n", product_id);

    				cJSON* fw_version_obj = cJSON_GetObjectItem(serviceEvent, "fw_version");
	char * fw_version = fw_version_obj != NULL && fw_version_obj->type == cJSON_String ? fw_version_obj->valuestring : NULL;    //get value of fw_version
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), fw_version %s\n", fw_version);

    				cJSON* sw_version_obj = cJSON_GetObjectItem(serviceEvent, "sw_version");
	char * sw_version = sw_version_obj != NULL && sw_version_obj->type == cJSON_String ? sw_version_obj->valuestring : NULL;    //get value of sw_version
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), sw_version %s\n", sw_version);

    				cJSON* status_obj = cJSON_GetObjectItem(serviceEvent, "status");
	char * status = status_obj != NULL && status_obj->type == cJSON_String ? status_obj->valuestring : NULL;    //get value of status
    				printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), status %s\n", status);


    				Test_batchPropertiesReport(); //command response

                }
                else if(!strcmp(event_type, "delete_sub_device_notify"))    //delete a sub device
                {
                	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), delete a sub device.\n");
                }
                else
                {
                	printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: handleEventsDown(), default.\n");
                }

			}

		}
	}

	cJSON_Delete(root);
}

void setConnectConfig(){

	FILE *file;
	long length;
	char *content;
	cJSON *json;

	file=fopen("./ClientConf.json","rb");
	fseek(file,0,SEEK_END);
	length = ftell(file);
	fseek(file,0,SEEK_SET);
	content = (char*)malloc(length+1);
	fread(content,1,length,file);
	fclose(file);

	json = cJSON_Parse(content);

	username_ = JSON_GetStringFromObject(json, "deviceId", NULL);
	password_ = JSON_GetStringFromObject(json, "secret", NULL);
	char *url = JSON_GetStringFromObject(json, "serverUri", NULL);

	deleteSubStr(url,"ssl://");
	deleteSubStr(url,":8883");

	serverIp_ = url;
}


//----------------------------------------------------------------------------------------------------------------------------------------------

void setAuthConfig()
{
    IOTA_ConfigSetStr(EN_IOTA_CFG_MQTT_ADDR, serverIp_);
    IOTA_ConfigSetUint(EN_IOTA_CFG_MQTT_PORT, port_);
    IOTA_ConfigSetStr(EN_IOTA_CFG_DEVICEID, username_);
    IOTA_ConfigSetStr(EN_IOTA_CFG_DEVICESECRET, password_);

#ifdef _SYS_LOG
    IOTA_ConfigSetUint(EN_IOTA_CFG_LOG_LOCAL_NUMBER, LOG_LOCAL7);
    IOTA_ConfigSetUint(EN_IOTA_CFG_LOG_LEVEL, LOG_INFO);
#endif
}

void setMyCallbacks()
{
    IOTA_SetCallback(EN_IOTA_CALLBACK_CONNECT_SUCCESS, handleAuthSuccess);
    IOTA_SetCallback(EN_IOTA_CALLBACK_CONNECT_FAILURE, handleAuthFailure);
    IOTA_SetCallback(EN_IOTA_CALLBACK_CONNECTION_LOST, handleConnectionLost);

    IOTA_SetCallback(EN_IOTA_CALLBACK_DISCONNECT_SUCCESS, handleDisAuthSuccess);
    IOTA_SetCallback(EN_IOTA_CALLBACK_DISCONNECT_FAILURE, handleDisAuthFailure);

    IOTA_SetCallback(EN_IOTA_CALLBACK_SUBSCRIBE_SUCCESS, handleSubscribesuccess);
    IOTA_SetCallback(EN_IOTA_CALLBACK_SUBSCRIBE_FAILURE, handleSubscribeFailure);

    IOTA_SetCallback(EN_IOTA_CALLBACK_PUBLISH_SUCCESS, handlePublishSuccess);
    IOTA_SetCallback(EN_IOTA_CALLBACK_PUBLISH_FAILURE, handlePublishFailure);


    IOTA_SetCallback(EN_IOTA_CALLBACK_MESSAGE_DOWN, handleMessageDown);
    IOTA_SetCallbackWithTopic(EN_IOTA_CALLBACK_COMMAND_REQUEST, handleCommandRequest);
    IOTA_SetCallbackWithTopic(EN_IOTA_CALLBACK_PROPERTIES_SET, handlePropertiesSet);
    IOTA_SetCallbackWithTopic(EN_IOTA_CALLBACK_PROPERTIES_GET, handlePropertiesGet);
    IOTA_SetCallback(EN_IOTA_CALLBACK_SUB_DEVICE_MESSAGE_DOWN, handleEventsDown);

}

void myPrintLog(int level, char* format, va_list args)
{
    vprintf(format, args); //��־��ӡ�ڿ���̨
/*if you want to printf log in system log files,you can do this:
 *
 * vsyslog(level, format, args);
 * */
}

int main(int argc, char **argv)
{
#if defined(_DEBUG)
    setvbuf(stdout, NULL, _IONBF, 0); //in order to make the console log printed immediately at debug mode
#endif

	// 1. 创建套接字     
    // 常用的地址族： ipv4  ipv6  本地回环
    socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd == -1)
    {
        perror("socket: ");
        return -1;
    }
    
    // 2. 设置ip地址和端口号
    struct sockaddr_in server_info;
    bzero(&server_info, sizeof(server_info));   // 初始化
    server_info.sin_family = AF_INET;   // 选择地址族为IPV4
    server_info.sin_port = htons(50000);    // 设置端口号50000，要用htons来转成网络端口号
    server_info.sin_addr.s_addr = inet_addr("192.168.103.130"); // 设置ip地址"192.168.103.243"，要用inet_addr来实现转成网络IP号
    
    // 3. 初始化客户端地址结构
    bzero(&clinet_info, sizeof(clinet_info));
    len = sizeof(struct sockaddr_in);

    // 3. 绑定/生效
    bind(socket_fd, (struct sockaddr *)&server_info, len);




    IOTA_SetPrintLogCallback(myPrintLog);

    setConnectConfig();

    printfLog(EN_LOG_LEVEL_INFO, "AgentLiteDemo: start test ===================>\n");

    if (IOTA_Init(workPath) > 0)
    {
        printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: IOTA_Init() error, init failed\n");
        return 1;
    }

    setAuthConfig();
    setMyCallbacks();

    //see handleLoginSuccess and handleLoginFailure for login result
    int ret = IOTA_Connect();
    if (ret != 0)
    {
        printfLog(EN_LOG_LEVEL_ERROR, "AgentLiteDemo: IOTA_Auth() error, Auth failed, result %d\n", ret);
    }

    timeSleep(1500);
    int count = 0;
    while(count < 10000)
    {

//        //message up
//        Test_messageReport();

        //properties report
        Test_propertiesReport();

//        //batchProperties report
//        Test_batchPropertiesReport();
//
//        //command response
//        Test_commandResponse("1005");
//
//        timeSleep(1500);
//
//        //propSetResponse
//        Test_propSetResponse("1006");
//
//        timeSleep(1500);
//
//        //propSetResponse
//        Test_propGetResponse("1007");

        timeSleep(sleepTime);

        count++;
    }

    while (1)
	{
		timeSleep(50);
	}

    return 0;
}

