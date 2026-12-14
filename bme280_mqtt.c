#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "esp_wifi.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "protocol_examples_common.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include <inttypes.h>
#include "lwip/sockets.h"
#include "lwip/dns.h"
#include "lwip/netdb.h"

#include "esp_log.h"
#include "mqtt_client.h"

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_err.h"

#include "bme280.h"

#include "mqtt_client.h"

#define WIFI_SSID "aumraj_tikona"
#define WIFI_PASS "aumraj_tikona"


/*MQTT TOPIC*/
static const char *TAG = "MQTT_EXAMPLE";
#define TAG_BME280 "BME280"

#define MAX_RETRY 10   //the maximum number of connection attempts.


#define MQTT_PUB_TEMP_BME280 "esp32/bme280/temperature"
#define MQTT_PUB_HUM_BME280 "esp32/bme280/humidity"
#define MQTT_PUB_PRES_BME280 "esp32/bme280/pressure"

/*I2C configuration  */

#define SDA_PIN GPIO_NUM_22
#define SCL_PIN GPIO_NUM_21
#define I2C_MASTER_ACK 0
#define I2C_MASTER_NACK 1
#define I2C_MASTER_NUM              0
#define I2C_MASTER_FREQ_HZ          100000
#define I2C_MASTER_TX_BUF_DISABLE   0    /*!< I2C master doesn't need buffer */
#define I2C_MASTER_RX_BUF_DISABLE   0    /*!< I2C master doesn't need buffer */

#define BME280_ADDR 0x76


/*Global Variables */
static volatile int MQTT_CONNECTED = 0;   // a flag indicating the connection status of the MQTT client.
esp_mqtt_client_handle_t client = NULL;   //handle to the MQTT client instance.


/* I2C Master Initialization */
void i2c_master_scan()
{
	int i;
	esp_err_t espRc;
	printf("Scanning I2C bus...\n");
	for (i = 0; i < 128; i++)
	{
		i2c_cmd_handle_t cmd = i2c_cmd_link_create();
		i2c_master_start(cmd);
		i2c_master_write_byte(cmd, (i << 1) | I2C_MASTER_WRITE, true);
		i2c_master_stop(cmd);
		espRc = i2c_master_cmd_begin(I2C_NUM_0, cmd, 10 / portTICK_PERIOD_MS);
		if (espRc == ESP_OK)
		{
			printf("Found address: 0x%X\n", i);
		}
		i2c_cmd_link_delete(cmd);
	}
}

static esp_err_t i2c_master_init()
{
	i2c_config_t conf;
	conf.mode = I2C_MODE_MASTER;
	conf.sda_io_num = SDA_PIN;
	conf.sda_pullup_en = GPIO_PULLUP_ENABLE; // Enables the internal pull-up resistor for the SDA line. This is necessary for proper I2C communication
	conf.scl_io_num = SCL_PIN;
	conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
	conf.clk_flags = 0;                    //Initializes the clock flags to 0. These flags can be used to modify the behavior of the I2C clock, but setting them to 0 is a common default.
	conf.master.clk_speed = I2C_MASTER_FREQ_HZ; //Sets the I2C clock speed. I2C_MASTER_FREQ_HZ should be defined elsewhere in your code, typically as a constant representing the desired clock frequency in Hertz.

	esp_err_t err = i2c_param_config(I2C_MASTER_NUM, &conf); // Calls the i2c_param_config function to configure the I2C driver with the settings in conf. I2C_MASTER_NUM is the I2C port number, which should be defined elsewhere in your code. The function returns an error code that is stored in err.
	if (err != ESP_OK) {
		return err;
	}

	return i2c_driver_install(I2C_MASTER_NUM, conf.mode, I2C_MASTER_TX_BUF_DISABLE, I2C_MASTER_RX_BUF_DISABLE, 0);
}


/* I2C Bus Read and Write Functions */
s8 BME280_I2C_bus_write(u8 dev_addr, u8 reg_addr, u8 *reg_data, u8 cnt) 
/*dev_addr: 8-bit unsigned integer representing the I2C address of the BME280 device.
reg_addr: 8-bit unsigned integer representing the register address in the BME280 device where data will be written.
reg_data: Pointer to an array of 8-bit unsigned integers containing the data to be written to the device.
cnt: 8-bit unsigned integer representing the number of bytes to be written.*/
{
	s32 iError = BME280_INIT_VALUE; 
	esp_err_t espRc; //Declares a variable espRc of type esp_err_t to store the return status of the ESP-IDF I2C functions.
	i2c_cmd_handle_t cmd = i2c_cmd_link_create(); //Creates a new I2C command link using i2c_cmd_link_create(), and stores the command handle in cmd.


	i2c_master_start(cmd); //Adds a start condition to the I2C command link. This signals the beginning of an I2C transaction.
	i2c_master_write_byte(cmd, (dev_addr << 1) | I2C_MASTER_WRITE, true); //Writes the device address to the I2C bus, shifted left by 1 bit and combined with the I2C_MASTER_WRITE flag (indicating a write operation). The true parameter specifies that an acknowledgment (ACK) check is required.

	i2c_master_write_byte(cmd, reg_addr, true); //Writes the register address to the I2C bus. The true parameter specifies that an acknowledgment (ACK) check is required.
	i2c_master_write(cmd, reg_data, cnt, true); //Writes cnt bytes of data from the reg_data array to the I2C bus. The true parameter specifies that an acknowledgment (ACK) check is required.
	i2c_master_stop(cmd); //Adds a stop condition to the I2C command link, signaling the end of the I2C transaction.

	espRc = i2c_master_cmd_begin(I2C_NUM_0, cmd, 10 / portTICK_PERIOD_MS); //Executes the I2C command link on I2C port I2C_NUM_0 with a timeout of 10 ticks (converted to milliseconds by dividing by portTICK_PERIOD_MS). The result is stored in espRc.

	if (espRc == ESP_OK)
	{
		iError = SUCCESS;
	}
	else
	{
		iError = ERROR;
	}
	i2c_cmd_link_delete(cmd); // Deletes the I2C command link to free up resources.

	return (s8)iError;
}

s8 BME280_I2C_bus_read(u8 dev_addr, u8 reg_addr, u8 *reg_data, u8 cnt)
/*dev_addr: The I2C address of the BME280 sensor.
reg_addr: The register address to read from.
reg_data: A pointer to a buffer where the read data will be stored.
cnt: The number of bytes to read.
*/
{
	s32 iError = BME280_INIT_VALUE;
	esp_err_t espRc;

	i2c_cmd_handle_t cmd = i2c_cmd_link_create();

	i2c_master_start(cmd);
	i2c_master_write_byte(cmd, (dev_addr << 1) | I2C_MASTER_WRITE, true);
	i2c_master_write_byte(cmd, reg_addr, true);

	i2c_master_start(cmd);
	i2c_master_write_byte(cmd, (dev_addr << 1) | I2C_MASTER_READ, true); //Writes the device address to the I2C command link with the read bit set.

	if (cnt > 1)/*If more than one byte is to be read, reads the bytes except the last one from the I2C bus into the reg_data buffer, sending an ACK after each byte.
*/
	{
		i2c_master_read(cmd, reg_data, cnt - 1, I2C_MASTER_ACK);
	}
	i2c_master_read_byte(cmd, reg_data + cnt - 1, I2C_MASTER_NACK); //Reads the last byte from the I2C bus into the reg_data buffer, sending a NACK after the byte.
	i2c_master_stop(cmd);

	espRc = i2c_master_cmd_begin(I2C_NUM_0, cmd, 10 / portTICK_PERIOD_MS); //Executes the I2C command link on I2C port 0 and waits for up to 10 ticks for it to complete.
	if (espRc == ESP_OK)
	{
		iError = SUCCESS;
	}
	else
	{
		iError = ERROR;
	}

	i2c_cmd_link_delete(cmd);

	return (s8)iError;
}

/*Delay Function*/
void BME280_delay_msek(u32 msek)
{
	vTaskDelay(msek / portTICK_PERIOD_MS);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
/**void handler_args: This is a generic pointer to any type of data, often used to pass user-defined arguments to the event handler.
esp_event_base_t base: This represents the base identifier for the event, indicating the module or subsystem that the event belongs to.
int32_t event_id: This is the unique identifier for the specific event within the base. It determines what kind of event occurred.
*void event_data: This is a pointer to additional data associated with the event. In this case, it will be cast to esp_mqtt_event_handle_t.
*/
{
    esp_mqtt_event_handle_t event = event_data; // This casts the event_data pointer to esp_mqtt_event_handle_t, which provides access to the specific MQTT event data.
    esp_mqtt_client_handle_t client = event->client; //This extracts the MQTT client handle from the event data, allowing interaction with the MQTT client that triggered the event.
    switch ((esp_mqtt_event_id_t)event_id)
    {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_CONNECTED");
        MQTT_CONNECTED = 1; // Set MQTT connection status to connected
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
        MQTT_CONNECTED = 0; // Set MQTT connection status to disconnected
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGI(TAG, "MQTT_EVENT_ERROR");
        break;

    default:
        ESP_LOGI(TAG, "Other event id:%d", event->event_id);
        break;
    }
}

static void mqtt_app_start(void) {
    ESP_LOGI(TAG, "STARTING MQTT");
	
    esp_mqtt_client_config_t mqtt_cfg = {    // This structure holds the configuration settings for the MQTT client.
        .broker.address.uri = "mqtt://mqtt.eclipseprojects.io", // Replace with your MQTTX broker address
    };

    client = esp_mqtt_client_init(&mqtt_cfg);   //his initializes the MQTT client with the configuration stored in mqtt_cfg and assigns the returned client handle to the client variable. The function esp_mqtt_client_init returns a handle to the MQTT client based on the provided configuration.
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, client); //This registers an event handler for the MQTT client. ESP_EVENT_ANY_ID indicates that the handler should be called for any MQTT event. mqtt_event_handler is the function that will handle these events. The client handle is passed to the event handler as its context.
    esp_mqtt_client_start(client); //This starts the MQTT client. After this call, the client will attempt to connect to the specified MQTT broker and handle events such as connection, disconnection, and message reception.
}


void Publisher_Task(void *params)
{
	struct bme280_t bme280 = {  //A bme280_t structure is initialized with function pointers and the device address for the BME280 sensor. These functions handle I2C communication and delays required by the sensor.
		.bus_write = BME280_I2C_bus_write,
		.bus_read = BME280_I2C_bus_read,
		.dev_addr = BME280_ADDR,
		.delay_msec = BME280_delay_msek};

	s32 com_rslt;  //Declaration of variables for storing the result of communication operations (com_rslt) and uncompensated sensor readings (v_uncomp_pressure_s32, v_uncomp_temperature_s32, and v_uncomp_humidity_s32).
	s32 v_uncomp_pressure_s32;
	s32 v_uncomp_temperature_s32;
	s32 v_uncomp_humidity_s32;

	com_rslt = bme280_init(&bme280); //Initialize the BME280 sensor by calling bme280_init with the bme280 structure. The result is stored in com_rslt.

	if (com_rslt == SUCCESS) //Check if the initialization was successful. If yes, log a message indicating successful initialization.
	{
		ESP_LOGI(TAG_BME280, "BME280 sensor initialized successfully");
		/*
Set various parameters for the BME280 sensor:
Oversampling settings for pressure, temperature, and humidity.
Standby duration and filter coefficient.
Power mode to normal.
*/		
		com_rslt += bme280_set_oversamp_pressure(BME280_OVERSAMP_16X);
		com_rslt += bme280_set_oversamp_temperature(BME280_OVERSAMP_2X);
		com_rslt += bme280_set_oversamp_humidity(BME280_OVERSAMP_1X);

		com_rslt += bme280_set_standby_durn(BME280_STANDBY_TIME_1_MS);
		com_rslt += bme280_set_filter(BME280_FILTER_COEFF_16);

		com_rslt += bme280_set_power_mode(BME280_NORMAL_MODE);

		if (com_rslt == SUCCESS)
		{
			while (true)
			{
				vTaskDelay(40 / portTICK_PERIOD_MS);
/*Read the uncompensated pressure, temperature, and humidity values from the sensor. The results are stored in the corresponding variables.

*/
				com_rslt = bme280_read_uncomp_pressure_temperature_humidity(
						&v_uncomp_pressure_s32, &v_uncomp_temperature_s32, &v_uncomp_humidity_s32);

				if (com_rslt == SUCCESS)
				{
					double temp = bme280_compensate_temperature_double(v_uncomp_temperature_s32);
					char temperature[12];
					sprintf(temperature, "%.2f degC", temp);

					double press = bme280_compensate_pressure_double(v_uncomp_pressure_s32) / 100; // Pa -> hPa
					char pressure[10];
					sprintf(pressure, "%.2f hPa", press);

					double hum = bme280_compensate_humidity_double(v_uncomp_humidity_s32);
					char humidity[10];
					sprintf(humidity, "%.2f %%", hum);

					ESP_LOGI(TAG_BME280, "Temperature: %s, Pressure: %s, Humidity: %s", temperature, pressure, humidity);

					// Publish to MQTT if connected
					if (MQTT_CONNECTED) //If the MQTT client is connected, publish the temperature, pressure, and humidity readings to the respective MQTT topics.
					{
						esp_mqtt_client_publish(client, MQTT_PUB_TEMP_BME280, temperature, 0, 0, 0);
						esp_mqtt_client_publish(client, MQTT_PUB_PRES_BME280, pressure, 0, 0, 0);
						esp_mqtt_client_publish(client, MQTT_PUB_HUM_BME280, humidity, 0, 0, 0);
					}

					vTaskDelay(5000 / portTICK_PERIOD_MS); // 5 sec Delay between readings
				}
				else
				{
					ESP_LOGE(TAG_BME280, "Error reading sensor data. Code: %d", com_rslt);
				}
			}
		}
		else
		{
			ESP_LOGE(TAG_BME280, "Error setting sensor parameters. Code: %d", com_rslt);
		}
	}
	else
	{
		ESP_LOGE(TAG_BME280, "Error initializing BME280 sensor. Code: %d", com_rslt);
	}

	vTaskDelete(NULL); // Delete task if it ever exits
}


void app_main(void)
{
	ESP_LOGI(TAG, "[APP] Startup..");
	ESP_LOGI(TAG, "[APP] Free memory: %" PRIu32 " bytes", esp_get_free_heap_size()); //Logs the amount of free heap memory available. The esp_get_free_heap_size() function returns the free memory in bytes.


	ESP_LOGI(TAG, "[APP] IDF version: %s", esp_get_idf_version());

	esp_log_level_set("*", ESP_LOG_INFO);
	esp_log_level_set("mqtt_client", ESP_LOG_VERBOSE);
	esp_log_level_set("mqtt_example", ESP_LOG_VERBOSE);
	esp_log_level_set("transport_base", ESP_LOG_VERBOSE);
	esp_log_level_set("esp-tls", ESP_LOG_VERBOSE);
	esp_log_level_set("transport", ESP_LOG_VERBOSE);
	esp_log_level_set("outbox", ESP_LOG_VERBOSE);

	ESP_ERROR_CHECK(nvs_flash_init()); //Initializes the non-volatile storage (NVS) flash. This is used to store data that needs to persist across resets.
	ESP_ERROR_CHECK(esp_netif_init());  //Initializes the network interface. This is necessary for network connectivity.
	ESP_ERROR_CHECK(esp_event_loop_create_default());  //Creates the default event loop. This is used to handle events such as network events, timers, and custom events.

	/*This helper function configures Wi-Fi or Ethernet, as selected in menuconfig.
	 * Read "Establishing Wi-Fi or Ethernet Connection" section in
	 * examples/protocols/README.md for more information about this function.
	 */
	ESP_ERROR_CHECK(example_connect()); //Connects to Wi-Fi or Ethernet, depending on the configuration. This function is part of the example code and handles the network connection setup.



	i2c_master_init(); // Initialize I2C
	i2c_master_scan();
	mqtt_app_start();
	xTaskCreate(Publisher_Task, "Publisher_Task", 4096, NULL, 5, NULL);// his task is responsible for reading sensor data and publishing it to the MQTT broker.
}
