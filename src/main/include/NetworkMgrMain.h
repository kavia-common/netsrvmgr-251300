/*
 * If not stated otherwise in this file or this component's Licenses.txt file the
 * following copyright and licenses apply:
 *
 * Copyright 2016 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
*/

#ifndef _NETWORKMGRMAIN_H_
#define _NETWORKMGRMAIN_H_


#include <stdio.h>
#include <sys/types.h>
#include <signal.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <glib.h>


extern "C" {
#include "cJSON.h"
#ifdef ENABLE_SD_NOTIFY
#include <systemd/sd-daemon.h>
#endif
}

#include "logging.h"
#include "NetworkMedium.h"

#ifdef ENABLE_IARM
#include "irMgr.h"
#include "comcastIrKeyCodes.h"
#include "libIARM.h"
#endif

/**
 * @addtogroup NETSRVMGR_TYPES
 * @{
 */
#define IARM_BUS_NM_SRV_MGR_NAME "NET_SRV_MGR"

#define WIFI_CONFIG "WiFiMgr_Config"

#define MAX_TIMEOUT_ON_DISCONNECT       "MAX_TIMEOUT_ON_DISCONNECT"
#define ENABLE_LOST_FOUND_RUN           "ENABLE_LOST_FOUND"
#define LAF_CONNECT_RETRY_INTERVAL      "LAF_CONNECT_RETRY_INTERVAL"
#define LAF_CONNECT_START_INTERVAL      "LAF_CONNECT_START_INTERVAL"
#define AUTHSERVER_URL                  "AUTHSERVER_URL"
#define GET_AUTHTOKEN_URL               "GET_AUTHTOKEN_URL"
#define GET_LFAT_URL                    "GET_LFAT_URL"
#define SET_LFAT_URL                    "SET_LFAT_URL"
#define DISABLE_WPS_XRE                 "disableWpsXRE"
#define LFAT_VERSION                    "LFAT_VERSION"
#define LFAT_TTL                        "LFAT_TTL"
#define LAF_CONNECTION_RETRY            "LAF_CONNECTION_RETRY"

#define STUN_CONFIG                     "Stun_Config"
#define STUN_SERVER                     "STUN_SERVER"
#define STUN_PORT                       "STUN_PORT"
#define STUN_INTERFACE                  "STUN_INTERFACE"
#define STUN_IPV6                       "STUN_IPV6"
#define STUN_BIND_TIMEOUT               "STUN_BIND_TIMEOUT"
#define STUN_CACHE_TIMEOUT              "STUN_CACHE_TIMEOUT"

#define CONNECTIVITY_CONFIG              "Connectivity_Config"
#define CONNECTIVITY_MONITOR_ENABLE      "CONNECTIVITY_MONITOR_ENABLE"
#define CONNECTIVITY_MONITOR_INTERVAL    "CONNECTIVITY_MONITOR_INTERVAL"
#define CONNECTIVITY_ENDPOINT_1          "CONNECTIVITY_ENDPOINT_1"
#define CONNECTIVITY_ENDPOINT_2          "CONNECTIVITY_ENDPOINT_2"
#define CONNECTIVITY_ENDPOINT_3          "CONNECTIVITY_ENDPOINT_3"
#define CONNECTIVITY_ENDPOINT_4          "CONNECTIVITY_ENDPOINT_4"
#define CONNECTIVITY_ENDPOINT_5          "CONNECTIVITY_ENDPOINT_5"
#define CAPTIVEPORTAL_MAX_LEN                  512
#define CONNECTIVITY_URL_MAX_LENGTH            512
#define CONNECTIVITY_ENDPOINT_MAX              5

#define WIFI_BCK_PATHNAME				"/opt/persistent/wifi"
#define WIFI_BCK_FILENAME				"/opt/persistent/wifi/wifiConnectionInfo.json"
#define WIFI_CONN_DETAILS				"wifi_conn_details"
#define SSID_STR                        "ssid"
#define PSK_STR                         "psk"
#define CONN_TYPE                       "conn_type"
#define MAX_TIME_OUT_PERIOD             60
#define BUFFER_SIZE_128                 128

/*Telemetery logging file configurations */
#define TELEMETRY_LOGGING_PARAM_FILE    "/etc/netsrvmgr_Telemetry_LoggingParams.json"
#define T_PERIOD_1_INTERVAL             "wifi_period1_time"
#define T_PERIOD_1_PARAMETER_LIST       "wifi_parameter_list_period1"
#define T_PERIOD_2_INTERVAL             "wifi_period2_time"
#define T_PERIOD_2_PARAMETER_LIST       "wifi_parameter_list_period2"


typedef struct {
    int timePeriod;
    GList* paramlist;
} telemetryParams;

typedef enum _NSM_InternetState{
    NO_INTERNET,
    LIMITED_INTERNET,
    CAPTIVE_PORTAL,
    FULLY_CONNECTED
} NSM_InternetState_t;

typedef enum _WiFiResult
{
    WiFiResult_ok= 0,
    WiFiResult_notFound,
    WiFiResult_inUse,
    WiFiResult_readError,
    WiFiResult_writeError,
    WiFiResult_invalidParameter,
    WiFiResult_fail
} WiFiResult;

typedef struct  _wifiMgrConfigProps
{
    unsigned short max_timeout;
    bool bEnableLostFound;
    unsigned short lnfRetryInSecs;
    unsigned short lnfStartInSecs;
    char authServerURL[BUFFER_SIZE_128];
    bool disableWpsXRE;
    char getAuthTokenUrl[BUFFER_SIZE_128];
    char getLfatUrl[BUFFER_SIZE_128];
    char setLfatUrl[BUFFER_SIZE_128];
    char lfatVersion[BUFFER_SIZE_128];
    unsigned short lnfRetryCount;
    unsigned int lfatTTL;
} wifiMgrConfigProps;

typedef struct _stunConfigProps
{
    char server[BUFFER_SIZE_128];
    uint16_t port;
    bool ipv6;
    char interface[16];
    uint16_t bind_timeout;
    uint16_t cache_timeout;
} stunConfigProps;

typedef struct _connectivityConfigProgs
{
    char endpoints[CONNECTIVITY_ENDPOINT_MAX][CONNECTIVITY_URL_MAX_LENGTH];
    int monitorInterval_sec;   // seconds
    bool enableMonitoring;
} connectivityConfigProgs;

typedef struct  _netMgrConfigProps
{
    wifiMgrConfigProps wifiProps;
    stunConfigProps stunProps;
    connectivityConfigProgs connectivityConfig;
} netMgrConfigProps;

/** @} */  //END OF GROUP NETSRVMGR_TYPES

#if !defined(ENABLE_XCAM_SUPPORT) && !defined(XHB1) && !defined(XHC3)
bool isInterfaceEnabled(const char* interface, bool& enabled);
#endif // if !defined(ENABLE_XCAM_SUPPORT) && !defined(XHB1) && !defined(XHC3)

#endif /* _NETWORKMGRMAIN_H_ */
