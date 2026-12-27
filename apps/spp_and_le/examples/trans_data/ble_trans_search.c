/* Modified for Nexfoot; upstream notices are retained. */
/*********************************************************************************************
    *   Filename        : ble_trans_search.c

    *   Description     : 配置搜索指定的services

    *   Author          :JM

    *   Email           : zh-jieli.com

    *   Last modifiled  : 2022-9-17 11:14

    *   Copyright:(c)JIELI  2011-2016  @ , All Rights Reserved.
*********************************************************************************************/
/*
 * 修改日期: 2026-02-10
 * 修改说明: 按方案2，将GATT Client搜索表切换为BLE MIDI(UUID128)，并增加BLE MIDI收发句柄与发送接口
 */
#include "system/app_core.h"
#include "system/includes.h"

#include "app_config.h"
#include "app_action.h"

#include "btstack/btstack_task.h"
#include "btstack/bluetooth.h"
#include "user_cfg.h"
#include "vm.h"
#include "btcontroller_modules.h"
#include "bt_common.h"
#include "3th_profile_api.h"
#include "le_common.h"
#include "rcsp_bluetooth.h"
#include "custom_cfg.h"
#include "btstack/btstack_event.h"
#include "le_client_demo.h"
#include "gatt_common/le_gatt_common.h"
// 修改日期: 2026-02-10, 修改说明: 引入统一连接状态接口(连接后停止分时切换/禁止再开scan&adv)
/* Before ble_trans.h, which includes md400_mustang.h. */
#ifdef MUSTANG_LOCK
#error "md400_mustang.h was included before its locks were defined"
#endif
#define MUSTANG_LOCK()   local_irq_disable()
#define MUSTANG_UNLOCK() local_irq_enable()
#include "ble_trans.h"
#include "md400_mustang.h"

#if CONFIG_APP_SPP_LE && CONFIG_BT_GATT_CLIENT_NUM

#if LE_DEBUG_PRINT_EN
#define log_info(x, ...)  printf("[TRANS-SEARCH]" x " ", ## __VA_ARGS__)
#define log_info_hexdump  put_buf

#else
#define log_info(...)
#define log_info_hexdump(...)
#endif


static int trans_client_event_packet_handler(int event, u8 *packet, u16 size, u8 *ext_param);
static void trans_scan_conn_config_set(struct ctl_pair_info_t *pair_info);
int trans_client_search_remote_profile(u16 conn_handle);
int trans_client_search_remote_stop(u16 conn_handle);

const gatt_client_cfg_t trans_client_init_cfg = {
    .event_packet_handler = trans_client_event_packet_handler,
};
//---------------------------------------------------------------------------
#define UUID_HANDLE_MAX   16
typedef struct {
    u16 uuid16;
    /* u16 uuid128[16]; */
    u16 value_handle;
    u16 properties;
} match_uuid_t;
static match_uuid_t uuid_handle_table[UUID_HANDLE_MAX];
static u16 match_uuid_cnt;

static u16 trans_client_conn_handle;
static u16 trans_client_read_handle;
static u16 trans_client_write_handle;
static u16 trans_client_notify_handle;
static u16 trans_client_midi_io_handle;
static u16 trans_client_midi_properties;
static att_op_type_e trans_client_midi_write_op;
static u16 trans_mustang_request_handle;
static u16 trans_mustang_response_handle;
static att_op_type_e trans_mustang_write_op;
static volatile u8 trans_mustang_ready;
static mustang_t trans_mustang;
static char (*trans_mustang_name_store)[MUSTANG_NAME_LEN];
/* To unpack a preset in; without it the tiles keep their general names. Never
 * malloc this: little heap is left with BLE and USB up, and the ROM allocator
 * asserts instead of returning NULL. */
static u8 *trans_mustang_window;

/* The amp last connected to: address and its type. */
static u8 trans_amp[7];
static trans_amp_lock_t trans_amp_lock; /* magic, address and type, on */
static u8 trans_amp_skip;               /* let another amp answer first */
static u32 trans_amp_skip_ms;
#define TRANS_AMP_SKIP_MS 8000

trans_amp_lock_t *trans_mustang_amp_lock(void)
{
    return &trans_amp_lock;
}

/* Locks to the connected amp, or unlocks. Returns 1 if that changed anything. */
u8 trans_mustang_amp_lock_toggle(void)
{
    if (!trans_amp_lock.on && !trans_mustang_ready) {
        return 0;
    }
    local_irq_disable();
    if (!trans_amp_lock.on) {
        memcpy(trans_amp_lock.amp, trans_amp, sizeof(trans_amp));
    }
    trans_amp_lock.on = !trans_amp_lock.on;
    local_irq_enable();
    return 1;
}

/* Before dropping the link: give any other amp the first chance. */
void trans_mustang_amp_next(void)
{
    trans_amp_skip_ms = sys_timer_get_ms();
    trans_amp_skip = !trans_amp_lock.on;
}

static u8 trans_amp_allowed(const u8 *address, u8 type)
{
    const u8 *amp = trans_amp_lock.on ? trans_amp_lock.amp : trans_amp;
    u8 same = !memcmp(amp, address, 6) && (amp[6] == type);

    if (trans_amp_lock.on) {
        return same;
    }
    return !(same && trans_amp_skip && ((u32)(sys_timer_get_ms() - trans_amp_skip_ms) < TRANS_AMP_SKIP_MS));
}

#define TRANS_TEST_READ_SEND            0 //测试发数
//---------------------------------------------------------------------------
static const u8 ble_midi_service_uuid128[16] = {0x03, 0xB8, 0x0E, 0x5A, 0xED, 0xE8, 0x4B, 0x33, 0xA7, 0x51, 0x6C, 0xE3, 0x4E, 0xC4, 0xC7, 0x00};
static const u8 ble_midi_io_char_uuid128[16] = {0x77, 0x72, 0xE5, 0xDB, 0x38, 0x68, 0x41, 0x12, 0xA1, 0xA9, 0xF2, 0x66, 0x9D, 0x10, 0x6B, 0xF3};
// 修改日期: 2026-02-10, 修改说明: 增加分时互斥角色标志位(主机扫描时才允许按BLE MIDI UUID尝试连接)
static u8 trans_midi_scan_connect_enable;

#ifndef CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG
#define CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG 0
#endif

// 修改日期: 2026-02-10, 修改说明: 主机扫描时解析并打印广播设备名称(AD type: 0x09/0x08)
static u8 trans_adv_get_local_name(const u8 *adv_data, u8 adv_len, u8 *name_buf, u8 name_buf_len)
{
    u8 i = 0;
    u8 field_len;
    u8 ad_type;

    if (!adv_data || !adv_len || !name_buf || (name_buf_len < 2)) {
        return 0;
    }

    while ((i + 1) < adv_len) {
        field_len = adv_data[i];
        if (field_len == 0) {
            break;
        }
        if ((i + field_len) >= adv_len) {
            break;
        }
        ad_type = adv_data[i + 1];
        if ((ad_type == 0x09) || (ad_type == 0x08)) {
            u8 name_len = field_len - 1;
            u8 copy_len = (name_len < (name_buf_len - 1)) ? name_len : (name_buf_len - 1);
            memcpy(name_buf, &adv_data[i + 2], copy_len);
            name_buf[copy_len] = 0;
            return copy_len;
        }
        i += (field_len + 1);
    }
    return 0;
}

//指定搜索uuid
//指定搜索uuid
static const target_uuid_t  jl_trans_search_uuid_table[] = {

    {
        .services_uuid16 = 0,
        .services_uuid128 = {0x03, 0xB8, 0x0E, 0x5A, 0xED, 0xE8, 0x4B, 0x33, 0xA7, 0x51, 0x6C, 0xE3, 0x4E, 0xC4, 0xC7, 0x00},
        .characteristic_uuid16 = 0,
        .characteristic_uuid128 = {0x77, 0x72, 0xE5, 0xDB, 0x38, 0x68, 0x41, 0x12, 0xA1, 0xA9, 0xF2, 0x66, 0x9D, 0x10, 0x6B, 0xF3},
        .opt_type = ATT_PROPERTY_NOTIFY,
    },
    /* Fender Mustang Micro Plus: responses, then requests. */
    {
        .services_uuid16 = 0,
        .services_uuid128 = {0x90, 0x55, 0x95, 0x80, 0xb7, 0x07, 0x11, 0xee, 0xac, 0xb1, 0x7b, 0x7e, 0x30, 0xf1, 0xaf, 0x54},
        .characteristic_uuid16 = 0,
        .characteristic_uuid128 = {0x10, 0x17, 0xad, 0xcc, 0xdc, 0xbc, 0x43, 0x87, 0xa5, 0x9f, 0x25, 0x46, 0xb2, 0xea, 0x5b, 0xb0},
        .opt_type = ATT_PROPERTY_NOTIFY,
    },
    {
        .services_uuid16 = 0,
        .services_uuid128 = {0x90, 0x55, 0x95, 0x80, 0xb7, 0x07, 0x11, 0xee, 0xac, 0xb1, 0x7b, 0x7e, 0x30, 0xf1, 0xaf, 0x54},
        .characteristic_uuid16 = 0,
        .characteristic_uuid128 = {0x82, 0x0a, 0x7e, 0x34, 0x4e, 0x0a, 0x4f, 0x90, 0x85, 0x20, 0x04, 0xeb, 0xce, 0x35, 0xa3, 0xa1},
        .opt_type = 0, /* accept either write type; checked on match */
    },

};

//测试write数据操作
static void trans_client_test_read(void)
{
#if TRANS_TEST_READ_SEND
    int ret = 0;
    u16 tmp_handle = trans_client_conn_handle;

    if (tmp_handle && trans_client_read_handle) {
        ret = ble_comm_att_send_data(tmp_handle, trans_client_read_handle, 0, 0, ATT_OP_READ);
        log_info("test_read:%04x, %04x, %d ", tmp_handle, trans_client_read_handle, ret);
    }

    static int write_count;
    if (tmp_handle && trans_client_write_handle) {
        ret = ble_comm_att_send_data(tmp_handle, trans_client_write_handle, &write_count, 4, ATT_OP_WRITE_WITHOUT_RESPOND);
        log_info("test_write:%04x, %04x, %d ", tmp_handle, trans_client_write_handle, ret);
        if (!ret) {
            write_count++;
        }
    } else {
        write_count = 0;
    }

#endif
}

//配置扫描匹配连接的设备，已经连上后搜索匹配的profile uuid
static const gatt_search_cfg_t trans_client_search_config = {
    .match_devices = NULL,
    .match_devices_count = 0,
    .match_rssi_enable = 0,

    .search_uuid_group = jl_trans_search_uuid_table,
    .search_uuid_count = (sizeof(jl_trans_search_uuid_table) / sizeof(target_uuid_t)),
    .auto_enable_ccc = 1,
};

/*handle 转换 对应的uuid*/
static u16 __handle_to_uuid(u16 value_handle)
{
    u8 i;
    match_uuid_t *t;
    for (i = 0; i < match_uuid_cnt; i++) {
        t = &uuid_handle_table[i];
        if (t->value_handle == value_handle) {
            return t->uuid16;
        }
    }
    return 0xFFFF;
}

/*解析对应handle的数据内容*/
static void __read_info_handle(u16 value_handle, u8 *data, u16 len)
{
    u16 uuid16 = __handle_to_uuid(value_handle);
    switch (uuid16) {
    case 0x2a00:
        log_info("0x2a00: Device Name: %s", data);
        break;

    case 0x2a19:
        log_info("0x2a19: Battery Level: %d", data[0]);
        break;

    case 0x2a2b:
        log_info("0x2a2b: Current Time: %d-%d-%d %d:%d:%d week:%d",
                 (data[1] << 8) | data[0], data[2], data[3],
                 data[4], data[5], data[6], data[7]);
        break;

    case 0x2a0f:
        char utc = data[0];
        log_info("0x2a0f: Local Time Information: UTC:%d", utc / 4);
        break;

    case 0x2a29:
        log_info("0x2a29: Manufacturer Name String: %s", data);
        break;

    case 0x2a24:
        log_info("0x2a24: Model Number String: %s", data);
        break;

    default:
        break;
    }
}

//-------------------------------------------------------------------------------------
// 修改日期: 2026-02-10, 修改说明: BLE MIDI 设备广播解析(支持128bit Service UUID字段匹配)
static u8 trans_adv_has_uuid128(const u8 *adv_data, u8 adv_len, const u8 uuid128[16])
{
    u8 i = 0;
    const u8 *p = adv_data;

    while (i < adv_len) {
        u8 field_len;
        u8 field_type;
        u8 value_len;

        field_len = p[0];
        if (field_len == 0) {
            break;
        }
        if ((i + 1 + field_len) > adv_len) {
            break;
        }
        field_type = p[1];
        value_len = field_len - 1;

        if ((field_type == HCI_EIR_DATATYPE_MORE_128BIT_SERVICE_UUIDS) ||
            (field_type == HCI_EIR_DATATYPE_COMPLETE_128BIT_SERVICE_UUIDS)) {
            const u8 *uuid_list = &p[2];
            u8 uuid_list_len = value_len;
            u8 off = 0;
            while ((off + 16) <= uuid_list_len) {
                if (!memcmp(&uuid_list[off], uuid128, 16)) {
                    return 1;
                }
                {
                    u8 k;
                    u8 match = 1;
                    for (k = 0; k < 16; k++) {
                        if (uuid_list[off + k] != uuid128[15 - k]) {
                            match = 0;
                            break;
                        }
                    }
                    if (match) {
                        return 1;
                    }
                }
                off += 16;
            }
        }

        i += (field_len + 1);
        p += (field_len + 1);
    }

    return 0;
}

/* The amp's service UUID and name may arrive in separate reports. */
static u8 trans_adv_is_mustang(const u8 *adv_data, u8 adv_len)
{
    static const char name[] = "Mustang Micro Plus";
    u8 name_buf[32];

    if (trans_adv_has_uuid128(adv_data, adv_len, mustang_service_uuid)) {
        return 1;
    }
    return trans_adv_get_local_name(adv_data, adv_len, name_buf, sizeof(name_buf)) >= sizeof(name) - 1 &&
           !memcmp(name_buf, name, sizeof(name) - 1);
}

//-------------------------------------------------------------------------------------
//处理gatt 回调的事件，hci & gatt
static int trans_client_event_packet_handler(int event, u8 *packet, u16 size, u8 *ext_param)
{
    /* log_info("event: %02x,size= %d\n",event,size); */
    switch (event) {
    case GATT_COMM_EVENT_SCAN_ADV_REPORT: {
        adv_report_t *report_pt = (adv_report_t *)packet;
        if (!trans_midi_scan_connect_enable) {
            break;
        }

        /* 4 = scan response, which can carry the amp's name or service. */
        if (((report_pt->event_type == 0) || (report_pt->event_type == 1) || (report_pt->event_type == 4)) &&
            trans_adv_is_mustang(report_pt->data, report_pt->length)) {
            int ret;
            if (!trans_amp_allowed(report_pt->address, report_pt->address_type)) {
                break;
            }
            ble_gatt_client_scan_enable(0);
            ret = ble_gatt_client_create_connection_request(report_pt->address, report_pt->address_type, 0);
            printf("[MUSTANG] found amp rssi=%d connect ret=%d\r\n", report_pt->rssi, ret);
            if (ret) {
                ble_gatt_client_scan_enable(1);
            } else {
                trans_midi_scan_connect_enable = 0;
                memcpy(trans_amp, report_pt->address, 6);
                trans_amp[6] = report_pt->address_type;
                trans_amp_skip = 0;
            }
            break;
        }

        if (md400_mustang_mode()) {
            break; /* do not let another MIDI device take the connection */
        }
        if ((report_pt->event_type != 0) && (report_pt->event_type != 1)) {
            break;
        }
        // 修改日期: 2026-02-10, 修改说明: 只打印符合BLE MIDI(包含MIDI Service UUID128)的设备名称
        if (trans_adv_has_uuid128(report_pt->data, report_pt->length, ble_midi_service_uuid128)) {
            u8 name_buf[32];
#if CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG
            u8 has_name;
#endif
            if (trans_adv_get_local_name(report_pt->data, report_pt->length, name_buf, sizeof(name_buf))) {
                log_info("scan_midi:rssi:%d,name:%s", report_pt->rssi, name_buf);
            } else {
                log_info("scan_midi:rssi:%d,name:<unknown>", report_pt->rssi);
            }
#if CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG
            has_name = trans_adv_get_local_name(report_pt->data, report_pt->length, name_buf, sizeof(name_buf));
            printf("[TRANS-SEARCH] scan midi addr=%02X:%02X:%02X:%02X:%02X:%02X raw=%02X %02X %02X %02X %02X %02X type=%u evt=%u rssi=%d name=%s\r\n",
                   report_pt->address[5], report_pt->address[4], report_pt->address[3],
                   report_pt->address[2], report_pt->address[1], report_pt->address[0],
                   report_pt->address[0], report_pt->address[1], report_pt->address[2],
                   report_pt->address[3], report_pt->address[4], report_pt->address[5],
                   report_pt->address_type, report_pt->event_type, report_pt->rssi,
                   has_name ? (char *)name_buf : "<unknown>");
#endif

            int ret;
            ble_gatt_client_scan_enable(0);
            ret = ble_gatt_client_create_connection_request(report_pt->address, report_pt->address_type, 0);
#if CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG
            printf("[TRANS-SEARCH] connect request ret=%d\r\n", ret);
#endif
            if (ret) {
                ble_gatt_client_scan_enable(1);
            } else {
                trans_midi_scan_connect_enable = 0;
            }
        }
    }
    break;

    case GATT_COMM_EVENT_GATT_DATA_REPORT: {
        att_data_report_t *report_data = (void *)packet;
        switch (report_data->packet_type) {
        case GATT_EVENT_NOTIFICATION://notify
            if (trans_mustang_response_handle && report_data->value_handle == trans_mustang_response_handle) {
                mustang_notify(&trans_mustang, report_data->blob, report_data->blob_length,
                               sys_timer_get_ms());
                break;
            }
            if (trans_client_midi_io_handle && report_data->value_handle == trans_client_midi_io_handle) {
                // 修改日期: 2026-02-10, 修改说明: BLE MIDI client接收统一入口(落地rx_buf并触发上层回调)
                trans_ble_midi_on_rx(report_data->conn_handle, report_data->blob, report_data->blob_length);
            }
            break;

        case GATT_EVENT_INDICATION://indicate
            log_info("indicate_report:");
            break;

        case GATT_EVENT_CHARACTERISTIC_VALUE_QUERY_RESULT://read
            log_info("read_report:");
            __read_info_handle(report_data->value_handle, report_data->blob, report_data->blob_length);
            break;

        case GATT_EVENT_LONG_CHARACTERISTIC_VALUE_QUERY_RESULT://read long
            log_info("read_long_report:");
            __read_info_handle(report_data->value_handle, report_data->blob, report_data->blob_length);
            break;

        case GATT_EVENT_QUERY_COMPLETE:
            /*ATT读写操作等结果返回,对应spec的att error*/
            log_info("QUERY_COMPLETE:att_error: %02x\n", report_data->blob[0]);
            break;

        default:
            log_info("unknow_report:");
            break;
        }
        // 修改日期: 2026-02-10, 修改说明: 关闭TRANS-SEARCH数据上报调试打印(避免notify数据刷屏)
    }
    break;

    case GATT_COMM_EVENT_GATT_SEARCH_MATCH_UUID: {
        opt_handle_t *opt_hdl = packet;
        log_info("match:server_uuid= %04x,charactc_uuid= %04x,value_handle= %04x\n", \
                 opt_hdl->search_uuid->services_uuid16, opt_hdl->search_uuid->characteristic_uuid16, opt_hdl->value_handle);
        if (opt_hdl->search_uuid->services_uuid16 == 0) {
            log_info("match:server_uuid128:");
            log_info_hexdump(opt_hdl->search_uuid->services_uuid128, 16);
            log_info("[DEBUG] Searching for BLE MIDI service: ");
            log_info_hexdump(ble_midi_service_uuid128, 16);
        }
        if (opt_hdl->search_uuid->characteristic_uuid16 == 0) {
            log_info("match:charactc_uuid128:");
            log_info_hexdump(opt_hdl->search_uuid->characteristic_uuid128, 16);
            log_info("[DEBUG] Searching for BLE MIDI char: ");
            log_info_hexdump(ble_midi_io_char_uuid128, 16);
        }

        if (match_uuid_cnt < UUID_HANDLE_MAX) {
            uuid_handle_table[match_uuid_cnt].uuid16 = opt_hdl->search_uuid->characteristic_uuid16;
            uuid_handle_table[match_uuid_cnt].properties = opt_hdl->properties;
            uuid_handle_table[match_uuid_cnt].value_handle = opt_hdl->value_handle;
            match_uuid_cnt++;
        }

#if TRANS_TEST_READ_SEND
        //for test
#if CONFIG_BT_SM_SUPPORT_ENABLE
        if (opt_hdl->search_uuid->characteristic_uuid16 == 0x2a2b) {
#else
        if (opt_hdl->search_uuid->characteristic_uuid16 == 0x2a00) {
#endif
            trans_client_read_handle = opt_hdl->value_handle;
            log_info("get read_handle= %04x\n", trans_client_read_handle);
        }

        if (opt_hdl->search_uuid->characteristic_uuid16 == 0xae01) {
            trans_client_write_handle = opt_hdl->value_handle;
            log_info("get write_handle= %04x\n", trans_client_write_handle);
        }

        if (opt_hdl->search_uuid->characteristic_uuid16 == 0xae02) {
            trans_client_notify_handle = opt_hdl->value_handle;
            log_info("get notify_handle= %04x\n", trans_client_notify_handle);
        }

#endif

        if ((0 == opt_hdl->search_uuid->services_uuid16) &&
            (0 == memcmp(opt_hdl->search_uuid->services_uuid128, mustang_service_uuid, 16))) {
            if (!memcmp(opt_hdl->search_uuid->characteristic_uuid128, mustang_response_uuid, 16)) {
                trans_mustang_response_handle = opt_hdl->value_handle;
            } else if (opt_hdl->properties & (ATT_PROPERTY_WRITE_WITHOUT_RESPONSE | ATT_PROPERTY_WRITE)) {
                trans_mustang_request_handle = opt_hdl->value_handle;
                trans_mustang_write_op =
                    (opt_hdl->properties & ATT_PROPERTY_WRITE_WITHOUT_RESPONSE) ?
                    ATT_OP_WRITE_WITHOUT_RESPOND : ATT_OP_WRITE;
            }
            printf("[MUSTANG] match handle=%04x props=%02x\r\n", opt_hdl->value_handle, opt_hdl->properties);
            break;
        }

        if ((0 == opt_hdl->search_uuid->services_uuid16) &&
            (0 == opt_hdl->search_uuid->characteristic_uuid16) &&
            (0 == memcmp(opt_hdl->search_uuid->services_uuid128, ble_midi_service_uuid128, 16)) &&
            (0 == memcmp(opt_hdl->search_uuid->characteristic_uuid128, ble_midi_io_char_uuid128, 16)) &&
            (opt_hdl->properties & ATT_PROPERTY_NOTIFY) &&
            (opt_hdl->properties & (ATT_PROPERTY_WRITE_WITHOUT_RESPONSE | ATT_PROPERTY_WRITE))) {
            trans_client_midi_io_handle = opt_hdl->value_handle;
            trans_client_write_handle = opt_hdl->value_handle;
            trans_client_notify_handle = opt_hdl->value_handle;
            trans_client_midi_properties = opt_hdl->properties;
            trans_client_midi_write_op =
                (opt_hdl->properties & ATT_PROPERTY_WRITE_WITHOUT_RESPONSE) ?
                ATT_OP_WRITE_WITHOUT_RESPOND : ATT_OP_WRITE;
            log_info("get ble_midi_io_handle= %04x props=%02x op=%u\n",
                     trans_client_midi_io_handle, opt_hdl->properties,
                     trans_client_midi_write_op);
#if CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG
            printf("[TRANS-SEARCH] match midi io handle=%04x props=%02x write_op=%u\r\n",
                   trans_client_midi_io_handle, opt_hdl->properties,
                   trans_client_midi_write_op);
#endif
        } else if ((0 == opt_hdl->search_uuid->services_uuid16) &&
                   (0 == opt_hdl->search_uuid->characteristic_uuid16) &&
                   (0 == memcmp(opt_hdl->search_uuid->services_uuid128, ble_midi_service_uuid128, 16)) &&
                   (0 == memcmp(opt_hdl->search_uuid->characteristic_uuid128, ble_midi_io_char_uuid128, 16))) {
#if CONFIG_MD400_BLE_CENTRAL_SCAN_DIAG
            printf("[TRANS-SEARCH] reject midi io handle=%04x props=%02x need notify+write\r\n",
                   opt_hdl->value_handle, opt_hdl->properties);
#endif
        }
    }
    break;

    case GATT_COMM_EVENT_GATT_SEARCH_DESCRIPTOR_RESULT: {
        log_info("GATT_COMM_EVENT_GATT_SEARCH_DESCRIPTOR_RESULT");
        charact_descriptor_t *result_descriptor = ext_param;
    }
    break;

    case GATT_COMM_EVENT_GATT_SEARCH_PROFILE_COMPLETE:
        log_info("GATT_SEARCH_PROFILE_COMPLETE:%04x\n", little_endian_read_16(packet, 0));
        if (trans_client_conn_handle &&
            (trans_client_conn_handle == little_endian_read_16(packet, 0)) &&
            trans_mustang_request_handle && trans_mustang_response_handle) {
            mustang_reset(&trans_mustang, sys_timer_get_ms());
            trans_mustang.names = trans_mustang_name_store;
            trans_mustang.window = trans_mustang_window;
            trans_mustang_ready = 1;
            printf("[MUSTANG] amp ready\r\n");
            break;
        }
        if (trans_client_conn_handle &&
            (trans_client_conn_handle == little_endian_read_16(packet, 0)) &&
            !trans_client_midi_io_handle) {
            printf("[TRANS-SEARCH] BLE MIDI IO not found, disconnect handle=%04x\r\n",
                   trans_client_conn_handle);
            ble_comm_disconnect(trans_client_conn_handle);
        }
        break;

    case GATT_COMM_EVENT_CLIENT_STATE:
        log_info("client_state: handle=%02x,%02x\n", little_endian_read_16(packet, 1), packet[0]);
        // 修改日期: 2026-02-10, 修改说明: client连接/断开时同步统一连接状态，避免连接后仍分时切换
        {
            u16 conn_handle = little_endian_read_16(packet, 1);
            u8 st = packet[0];
            if (conn_handle) {
                if (st == BLE_ST_CONNECT) {
                    trans_client_search_remote_profile(conn_handle);
                    trans_comm_connected_handle_on_connect(conn_handle);
                } else if ((st == BLE_ST_DISCONN) || (st == BLE_ST_CONNECT_FAIL)) {
                    trans_client_search_remote_stop(conn_handle);
                    trans_comm_connected_handle_on_disconnect(conn_handle);
                }
            } else {
                if ((st == BLE_ST_DISCONN) || (st == BLE_ST_CONNECT_FAIL)) {
                    u16 cur = trans_comm_connected_handle_get();
                    if (cur) {
                        trans_client_search_remote_stop(cur);
                        trans_comm_connected_handle_on_disconnect(cur);
                    }
                }
            }
        }
        break;

    default:
        break;
    }
    return 0;
}

static void trans_mustang_clear(void)
{
    trans_mustang_ready = 0;
    trans_mustang_request_handle = 0;
    trans_mustang_response_handle = 0;
}

/*启动搜索服务*/
int trans_client_search_remote_profile(u16 conn_handle)
{
#if TRANS_CLIENT_SEARCH_PROFILE_ENABLE
    log_info("%s, conn_handle=%04x", __FUNCTION__, conn_handle);
    ble_gatt_server_adv_enable(0);
    trans_mustang_clear();
    ble_gatt_just_search_profile_start(conn_handle);
    trans_client_conn_handle = conn_handle;
    match_uuid_cnt = 0;
    trans_client_read_handle = 0;
    trans_client_write_handle = 0;
    trans_client_notify_handle = 0;
    trans_client_midi_io_handle = 0;
    trans_client_midi_properties = 0;
    trans_client_midi_write_op = 0;
    log_info("[DEBUG] Search started, waiting for GATT_COMM_EVENT_GATT_SEARCH_MATCH_UUID...");
#endif
    return 0;
}

/*停止搜索服务*/
int trans_client_search_remote_stop(u16 conn_handle)
{
#if TRANS_CLIENT_SEARCH_PROFILE_ENABLE
    log_info("%s", __FUNCTION__);
    if (conn_handle == trans_client_conn_handle) {
        trans_mustang_clear();
        ble_gatt_just_search_profile_stop(conn_handle);
        trans_client_conn_handle = 0;
        trans_client_read_handle = 0;
        trans_client_write_handle = 0;
        trans_client_notify_handle = 0;
        trans_client_midi_io_handle = 0;
        trans_client_midi_properties = 0;
        trans_client_midi_write_op = 0;
        ble_gatt_server_adv_enable(1);
    }
#endif
    return 0;
}

/*
 * 修改日期: 2026-02-10
 * 修改说明: BLE MIDI client发送能力查询(用于统一发送泵判断当前是否处于client链路)
 */
u8 trans_ble_midi_client_is_ready(void)
{
    return (trans_client_conn_handle && trans_client_midi_io_handle && trans_client_midi_write_op) ? 1 : 0;
}

void trans_ble_midi_client_diag(u16 *conn_handle, u16 *io_handle,
                                u16 *write_handle, u16 *notify_handle)
{
    if (conn_handle) {
        *conn_handle = trans_client_conn_handle;
    }
    if (io_handle) {
        *io_handle = trans_client_midi_io_handle;
    }
    if (write_handle) {
        *write_handle = trans_client_write_handle;
    }
    if (notify_handle) {
        *notify_handle = trans_client_notify_handle;
    }
}

/*
 * 修改日期: 2026-02-10
 * 修改说明: BLE MIDI client侧立即发送(用于统一发送泵内部调用)
 */
int trans_ble_midi_client_send_now(const u8 *data, u16 len)
{
    if (!data || !len) {
        return GATT_CMD_PARAM_ERROR;
    }
    if (!trans_client_conn_handle || !trans_client_midi_io_handle) {
        return GATT_CMD_STACK_NOT_RUN;
    }
    if (!trans_client_midi_write_op) {
        return GATT_CMD_PARAM_ERROR;
    }
    if (!ble_comm_att_check_send(trans_client_conn_handle, len)) {
        return GATT_BUFFER_FULL;
    }
    return ble_comm_att_send_data(trans_client_conn_handle, trans_client_midi_io_handle,
                                  (void *)data, len, trans_client_midi_write_op);
}


u8 trans_mustang_is_ready(void)
{
    return trans_mustang_ready;
}

void trans_mustang_midi(const u8 *data, u16 len)
{
    local_irq_disable();
    mustang_midi(&trans_mustang, data, len);
    local_irq_enable();
}

/* Set while the Mustang screen owns the buffer. Restarts the link's startup
 * messages, because one of them asks for the names. */
void trans_mustang_names(char *names, u8 *window)
{
    local_irq_disable();
    trans_mustang_window = window;
    trans_mustang_name_store = (char (*)[MUSTANG_NAME_LEN])names;
    if (trans_mustang_ready) {
        mustang_reset(&trans_mustang, sys_timer_get_ms());
    }
    trans_mustang.names = trans_mustang_name_store;
    trans_mustang.window = window;
    local_irq_enable();
}

void trans_mustang_view(mustang_view_t *view)
{
    local_irq_disable();
    mustang_view(&trans_mustang, view);
    view->link = trans_mustang_ready ? MUSTANG_LINK_READY : MUSTANG_LINK_SEARCH;
    view->amp_lock = trans_amp_lock.on;
    /* Whichever end the maker's part of the address is, the other end is in this. */
    view->amp[0] = trans_amp[0] ^ trans_amp[5];
    view->amp[1] = trans_amp[1] ^ trans_amp[4];
    local_irq_enable();
}

void trans_mustang_toggle(u8 effect)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_toggle(&trans_mustang, effect);
    local_irq_enable();
}

void trans_mustang_step(int delta)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_step(&trans_mustang, delta);
    local_irq_enable();
}

void trans_mustang_tap_open(u8 open)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_tap_open(&trans_mustang, open);
    local_irq_enable();
}

void trans_mustang_tap_turn(u8 effect, int clicks)
{
    u32 now = sys_timer_get_ms();

    local_irq_disable();
    if (trans_mustang_ready) mustang_tap_turn(&trans_mustang, effect, clicks, now);
    local_irq_enable();
}

void trans_mustang_tap(u8 effect)
{
    u32 now = sys_timer_get_ms();

    local_irq_disable();
    if (trans_mustang_ready) mustang_tap(&trans_mustang, effect, now);
    local_irq_enable();
}

void trans_mustang_dial(u8 dial, int clicks)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_dial(&trans_mustang, dial, clicks);
    local_irq_enable();
}

/* Kept while there's no link, so it applies as soon as the amp is back. */
void trans_mustang_expression(u8 value)
{
    local_irq_disable();
    mustang_expression(&trans_mustang, value);
    local_irq_enable();
}

void trans_mustang_pedals(u8 *pedals)
{
    local_irq_disable();
    trans_mustang.pedals = pedals;
    local_irq_enable();
}

u8 trans_mustang_pedal_assign(u8 knob)
{
    u8 did = 0;
    local_irq_disable();
    if (trans_mustang_ready) did = mustang_pedal_assign(&trans_mustang, knob);
    local_irq_enable();
    return did;
}

void trans_mustang_select(u8 slot)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_select(&trans_mustang, slot);
    local_irq_enable();
}

void trans_mustang_quiet(u8 on)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_quiet(&trans_mustang, on);
    local_irq_enable();
}

u8 trans_mustang_boost(u8 toggle)
{
    u8 did = 0;
    local_irq_disable();
    if (trans_mustang_ready && (toggle || trans_mustang.boost)) did = mustang_boost(&trans_mustang);
    local_irq_enable();
    return did;
}

u8 *trans_mustang_boost_set(void)
{
    return &trans_mustang.boost_set;
}

u8 trans_mustang_is_quiet(void)
{
    return trans_mustang_ready && trans_mustang.quiet;
}

void trans_mustang_swap(u8 effect, int clicks)
{
    u32 now = sys_timer_get_ms();

    local_irq_disable();
    if (trans_mustang_ready) mustang_swap(&trans_mustang, effect, clicks, now);
    local_irq_enable();
}

u8 trans_mustang_settings(u8 effect)
{
    u8 opened = 0;

    local_irq_disable();
    if (trans_mustang_ready) opened = mustang_settings_open(&trans_mustang, effect);
    local_irq_enable();
    return opened;
}

u8 trans_mustang_in_settings(void)
{
    return trans_mustang_ready && trans_mustang.set_open;
}

void trans_mustang_setting(u8 knob, int clicks)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_setting(&trans_mustang, knob, clicks);
    local_irq_enable();
}

void trans_mustang_settings_next(void)
{
    local_irq_disable();
    if (trans_mustang_ready && trans_mustang.set_open) trans_mustang.set_turn = 1; /* after the last change has gone out */
    local_irq_enable();
}

u8 trans_mustang_is_swapped(void)
{
    return trans_mustang_ready && trans_mustang.swapped;
}

void trans_mustang_save(void)
{
    u32 now = sys_timer_get_ms();

    local_irq_disable();
    if (trans_mustang_ready) mustang_save(&trans_mustang, now);
    local_irq_enable();
}

void trans_mustang_last(void)
{
    local_irq_disable();
    if (trans_mustang_ready) mustang_select(&trans_mustang, trans_mustang.previous);
    local_irq_enable();
}

/* Called from the 2 ms TX pump: startup, heartbeat and queued changes. */
void trans_mustang_tick(void)
{
    static u8 packet[MUSTANG_PACKET_MAX]; /* the systimer stack is small */
    u8 len;
    int ret = GATT_BUFFER_FULL;
    u32 now;

    if (!trans_mustang_ready) {
        return;
    }
    now = sys_timer_get_ms();
    local_irq_disable();
    len = mustang_next(&trans_mustang, now, packet);
    local_irq_enable();
    if (!len) {
        return;
    }
    if (ble_comm_att_check_send(trans_client_conn_handle, len)) {
        ret = ble_comm_att_send_data(trans_client_conn_handle, trans_mustang_request_handle,
                                     packet, len, trans_mustang_write_op);
    }
    local_irq_disable();
    if (ret == 0) {
        mustang_sent(&trans_mustang, now);
    } else {
        mustang_failed(&trans_mustang, now);
    }
    local_irq_enable();
}

/*固定默认配置,不做scan操作*/
static const scan_conn_cfg_t trans_client_scan_cfg = {
    .scan_auto_do = 0,
    .creat_auto_do = 0,
};

//trans client 初始化
void trans_client_init(void)
{
    log_info("%s", __FUNCTION__);
    ble_gatt_client_set_scan_config(&trans_client_scan_cfg);//默认要配置,但不开scan

#if TRANS_CLIENT_SEARCH_PROFILE_ENABLE
    ble_gatt_client_set_search_config(&trans_client_search_config);

#if TRANS_TEST_READ_SEND
    sys_timer_add(0, trans_client_test_read, 500);
#endif
#endif
}

//trans client exit
void trans_client_exit(void)
{
#if TRANS_CLIENT_SEARCH_PROFILE_ENABLE
    log_info("%s", __FUNCTION__);
#endif
}

/*
 * 修改日期: 2026-02-10
 * 修改说明: 分时互斥角色控制入口(主机扫描阶段才允许按BLE MIDI UUID尝试连接)
 */
void trans_client_set_midi_scan_connect_enable(u8 en)
{
    trans_midi_scan_connect_enable = !!en;
}

#endif
