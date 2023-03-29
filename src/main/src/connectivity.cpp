#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <vector>
#include <string>
#include <fstream>
#include <algorithm>
#include <time.h>
#include <curl/curl.h>
#include <atomic>
#include <stdlib.h>
#include <pthread.h>

#include "libIBus.h"
#include "libIARM.h"
#include "libIARMCore.h"
#include "NetworkMgrMain.h"
#include "netsrvmgrIarm.h"
#include "connectivity.h"
#include "logging.h"

extern netMgrConfigProps confProp;

static std::vector<std::string> g_endpoints { "http://clients3.google.com/generate_204",
                                                    "http://gstatic.com/generate_204",
                                                    "http://edge-http.microsoft.com/captiveportal/generate_204" };

NSM_InternetState_t PrevInternetMonitorState = NO_INTERNET;
static pthread_t connct_thrd = 0;
pthread_mutex_t endpoint_mutex = PTHREAD_MUTEX_INITIALIZER;

static std::vector<std::string> get_endpoints()
{
    LOG_ENTRY_EXIT;
    std::vector<std::string> endpoints;
    pthread_mutex_lock(&endpoint_mutex);
    for (auto endpoint : g_endpoints)
    {
        endpoints.push_back(endpoint);
    }
    pthread_mutex_unlock(&endpoint_mutex);
    return endpoints;
}

void set_endpoints(const std::vector<std::string>& endpoints)
{
    LOG_ENTRY_EXIT;
    pthread_mutex_lock(&endpoint_mutex);
    g_endpoints.clear();
    for (auto endpoint : endpoints)
    {
        g_endpoints.push_back(endpoint);
        LOG_INFO("endpoint = %s",endpoint.c_str());
    }
    LOG_INFO("endpoint size = %ld", g_endpoints.size());
    pthread_mutex_unlock(&endpoint_mutex);
}

static long current_time ()
{
    struct timespec ts;
    clock_gettime (CLOCK_MONOTONIC, &ts);
    return (ts.tv_sec * 1000) + (ts.tv_nsec / 1000000);
}

static NSM_InternetState_t check_response_code(const std::vector<int> &responses)
{
    nsm_connectivity_httpcode_t http_response_code = HttpStatus_respose_error;
    NSM_InternetState_t InternetConnectionState = NO_INTERNET;

    int size = responses.size();
    for (const auto& response : responses)
        LOG_DBG("response code = %d ", response);

    if (size == 1)
    {
         http_response_code = static_cast<nsm_connectivity_httpcode_t> (responses[0]);
    }
    else if (size == 2)
    {
         if (responses[0] == responses[1])
            http_response_code = static_cast<nsm_connectivity_httpcode_t> (responses[0]);
    }
    else if (size >= 3)
    {
        for (int i = 0; i < 2; i++) {

            int count = 1;
            for (int index = 1 + i; index < size; index++) {
                if (responses[i] == responses[index])
                    count++;
            }
            if (count >= size - 1) {
                http_response_code = static_cast<nsm_connectivity_httpcode_t> (responses[i]);
                break;
            }
        }
    }

    if ( http_response_code <= HttpStatus_respose_error )
    {
        LOG_ERR ("response code error = <%d> internet connection state = <%d>", http_response_code, InternetConnectionState);
        return InternetConnectionState;
    }

    switch(http_response_code)
    {
        case HttpStatus_200_OK:
            InternetConnectionState = LIMITED_INTERNET;
            break;
        case HttpStatus_204_No_Content:
            InternetConnectionState = FULLY_CONNECTED;
            break;
        case HttpStatus_302_Found:
        case HttpStatus_511_Authentication_Required:
            InternetConnectionState = CAPTIVE_PORTAL;
            break;
        default:
            InternetConnectionState = NO_INTERNET;
    }

    LOG_INFO ("Response code  = <%d> internet connection state = <%d>", http_response_code, InternetConnectionState);

    return InternetConnectionState;
}

static size_t writeFunction(void* ptr, size_t size, size_t nmemb, std::string* data) {
#ifdef DBG_CURL_GET_RESPONSE
    LOG_DBG("%s",(char*)ptr);
#endif
    return size * nmemb;
}

static NSM_InternetState_t check_internet_connection_state(const std::vector<std::string> &endpoints, char *c_portal, long timeout_ms)
{
    LOG_ENTRY_EXIT;

    long deadline = current_time() + timeout_ms, time_now = 0, time_earlier = 0;

    if(endpoints.size() < 1) {
        LOG_ERR("endpoints size error ! ");
        return NO_INTERNET;
    }

    CURLM *curl_multi_handle = curl_multi_init();
    if (!curl_multi_handle)
    {
        LOG_ERR("curl_multi_init returned NULL");
        return NO_INTERNET;
    }

    CURLMcode mc;
    std::vector<CURL*> curl_easy_handles;
    std::vector<int> http_responses;

    for (const auto& endpoint : endpoints)
    {
        CURL *curl_easy_handle = curl_easy_init();
        if (!curl_easy_handle)
        {
            LOG_ERR("endpoint = <%s> curl_easy_init returned NULL", endpoint.c_str());
            continue;
        }
        curl_easy_setopt(curl_easy_handle, CURLOPT_URL, endpoint.c_str());
        curl_easy_setopt(curl_easy_handle, CURLOPT_PRIVATE, endpoint.c_str());
        curl_easy_setopt(curl_easy_handle, CURLOPT_USERAGENT, "RDKCaptiveCheck/1.0");
        curl_easy_setopt(curl_easy_handle, CURLOPT_HTTPGET, 1L);
        curl_easy_setopt(curl_easy_handle, CURLOPT_WRITEFUNCTION, writeFunction);
        curl_easy_setopt(curl_easy_handle, CURLOPT_TIMEOUT_MS, deadline - current_time());
        if (rdk_dbg_enabled(LOG_NMGR, RDK_LOG_DEBUG) == TRUE || rdk_dbg_enabled(LOG_NMGR, RDK_LOG_TRACE2) == TRUE)
             curl_easy_setopt(curl_easy_handle, CURLOPT_VERBOSE, 1L);
        if (CURLM_OK != (mc = curl_multi_add_handle(curl_multi_handle, curl_easy_handle)))
        {
            LOG_ERR("endpoint = <%s> curl_multi_add_handle returned %d (%s)", endpoint.c_str(), mc, curl_multi_strerror(mc));
            curl_easy_cleanup(curl_easy_handle);
            continue;
        }
        curl_easy_handles.push_back(curl_easy_handle);
    }

    int handles, msgs_left;
    char *url = nullptr;

#if LIBCURL_VERSION_NUM < 0x074200
    int numfds, repeats = 0;
#endif
    char *endpoint;

    while (1)
    {
        if (CURLM_OK != (mc = curl_multi_perform(curl_multi_handle, &handles)))
        {
            LOG_ERR("curl_multi_perform returned %d (%s)", mc, curl_multi_strerror(mc));
            break;
        }

        for (CURLMsg *msg; NULL != (msg = curl_multi_info_read(curl_multi_handle, &msgs_left)); )
        {
            long response_code = -1;
            if (msg->msg != CURLMSG_DONE)
                continue;
            if (CURLE_OK == msg->data.result) {
                curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, &endpoint);
                if (curl_easy_getinfo(msg->easy_handle, CURLINFO_RESPONSE_CODE, &response_code) == CURLE_OK)  {
                    LOG_DBG("endpoint = <%s> response code <%ld>",endpoint, response_code);
                    if (HttpStatus_302_Found == response_code) {
                        if ( (curl_easy_getinfo(msg->easy_handle, CURLINFO_REDIRECT_URL, &url) == CURLE_OK) && url != nullptr) {
                            LOG_DBG("captive portal found !!!");
                            if (c_portal != NULL)
                               strncpy(c_portal, url, CAPTIVEPORTAL_MAX_LEN-1);
                        }
                    }
                }
             }
             else
                LOG_ERR("endpoint = <%s> error = %d (%s)", endpoint, msg->data.result, curl_easy_strerror(msg->data.result));
            http_responses.push_back(response_code);
        }

        time_earlier = time_now;
        time_now = current_time();
        if (handles == 0 || time_now >= deadline)
            break;
#if LIBCURL_VERSION_NUM < 0x074200
        if (CURLM_OK != (mc = curl_multi_wait(curl_multi_handle, NULL, 0, deadline - time_now, &numfds)))
        {
            LOG_ERR("curl_multi_wait returned %d (%s)", mc, curl_multi_strerror(mc));
            break;
        }
        if (numfds == 0)
        {
            repeats++;
            if (repeats > 1)
                usleep(10*1000); /* sleep 10 ms */
        }
        else
            repeats = 0;
#else
        if (CURLM_OK != (mc = curl_multi_poll(curl_multi_handle, NULL, 0, deadline - time_now, NULL)))
        {
            LOG_ERR("curl_multi_poll returned %d (%s)", mc, curl_multi_strerror(mc));
            break;
        }
#endif
    }
    LOG_INFO("endpoints count = %ld response count %ld, handles = %d, deadline = %ld, time_now = %ld, time_earlier = %ld",
        endpoints.size(),http_responses.size(), handles, deadline, time_now, time_earlier);

    for (const auto& curl_easy_handle : curl_easy_handles)
    {
        curl_easy_getinfo(curl_easy_handle, CURLINFO_PRIVATE, &endpoint);
        LOG_DBG("endpoint = <%s> terminating attempt", endpoint);
        curl_multi_remove_handle(curl_multi_handle, curl_easy_handle);
        curl_easy_cleanup(curl_easy_handle);
    }
    curl_multi_cleanup(curl_multi_handle);

    return check_response_code(http_responses);
}

void *connectivityMonitorThrd(void* arg)
{
    LOG_ENTRY_EXIT;
    int timeout = *(static_cast<int*>(arg));

    LOG_DBG("connectivity monitor init with %d sec timeout", timeout);
    while(1)
    {
        NSM_InternetState_t NewInternetState = get_internet_connectivity_state(NULL);
        if( (NewInternetState != PrevInternetMonitorState) )
        {
            LOG_INFO("Internet connection changed form %d to %d ", PrevInternetMonitorState, NewInternetState);
            PrevInternetMonitorState = NewInternetState;
            if (IARM_RESULT_SUCCESS == IARM_Bus_BroadcastEvent(IARM_BUS_NM_SRV_MGR_NAME, (IARM_EventId_t) IARM_BUS_NETWORK_MANAGER_EVENT_INTERNET_CONNECTION_CHANGED, (void *)&NewInternetState, sizeof(NewInternetState)))
            {
                LOG_INFO("Successfully send IARM_BUS_NETWORK_MANAGER_EVENT_INTERNET_CONNECTION_CHANGED event");
            }
        }
        sleep(timeout);
        LOG_INFO ("connectivity monitor %d sec timeout !", timeout);
    }
}

void enable_connectivity_monitor(int interval)
{
    LOG_ENTRY_EXIT;

    int ret = -1;
    static int monitorInterval;

    if(0 != connct_thrd) // running
    {
        disable_connectivity_monitor();
    }

    monitorInterval = interval;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

    if (0 != (ret = pthread_create(&connct_thrd, &attr, &connectivityMonitorThrd, &monitorInterval)))
    {
        LOG_ERR("connectivity monitor Thread failed <error = %d> ", ret);
    }
    else
    {
        LOG_INFO("connectivity monitor started with interval %d ", monitorInterval);
    }
}

void disable_connectivity_monitor()
{
    LOG_ENTRY_EXIT;
    if (connct_thrd)
    {
        if (pthread_cancel(connct_thrd) == -1)
        {
            LOG_ERR("connectivity monitor thread cancel failed!");
        }
        else
        {
            connct_thrd = 0;
            LOG_INFO("connectivity monitoring thread canceled");
        }
    }
    else
    {
        LOG_WARN("connectivity monitoring thread not activated yet");
    }
}

bool test_internet_connectivity (long timeout_ms)
{
    LOG_ENTRY_EXIT;
    NSM_InternetState_t InternetState = check_internet_connection_state (get_endpoints(), NULL, timeout_ms);
    LOG_DBG("test_connectivity = %d ", InternetState);
    return (InternetState == FULLY_CONNECTED ? true: false);
}

bool test_connectivity (long timeout_ms)
{
    LOG_ENTRY_EXIT;
    NSM_InternetState_t InternetState = check_internet_connection_state (get_endpoints(), NULL, timeout_ms);
    LOG_DBG("test_connectivity = %d ", InternetState);
    return (InternetState != NO_INTERNET ? true: false);
}

NSM_InternetState_t get_internet_connectivity_state(char *captive_portal)
{
    LOG_ENTRY_EXIT;
    long timeout_ms = 2000; // using timeout = 2s ( < default IARM call timeout of 5s)
    return check_internet_connection_state (get_endpoints(), captive_portal, timeout_ms);
}

void start_connectivity_check()
{
    LOG_ENTRY_EXIT;

    std::vector<std::string> endpoints;
    for (int eCount = 0 ; eCount < CONNECTIVITY_ENDPOINT_MAX ; eCount++) // maximum 5 enpoints
    {
        if(strlen(confProp.connectivityConfig.endpoints[eCount]) > 3) //minimum url length 3
        {
            endpoints.push_back(confProp.connectivityConfig.endpoints[eCount]);
        }
    }

    if(endpoints.size() < 1)
    {
        LOG_WARN("NO endpoint found Default endpoints");
    }
    else
    {
        set_endpoints(endpoints);
    }

    if (confProp.connectivityConfig.enableMonitoring)
    {
        LOG_DBG("starting internet connectivity monitoring ! %d sec ", confProp.connectivityConfig.monitorInterval_sec);
        enable_connectivity_monitor(confProp.connectivityConfig.monitorInterval_sec);
    }
}
