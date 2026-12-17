/* nwp.c's start (nwp_start): the module's init-complete waited for a
 * bounded time, with the host driver stood in for: a module that answers,
 * one that answers late, one that never does (the hang after a lockup),
 * the driver's own error */
#include "host.h"

/* FreeRTOS as nwp.c uses it, beyond the host's FreeRTOS.h: the tick
 * (host_rtos_ticks) moves on with each wait */
#include "FreeRTOS.h"
typedef void *TaskHandle_t;
typedef long BaseType_t;
#define pdFALSE 0
#define pdTRUE 1
#define portTICK_PERIOD_MS 1
#define rtos_ms host_rtos_ticks
static TaskHandle_t xTaskGetCurrentTaskHandle(void) { return (TaskHandle_t)1; }
static void vTaskDelay(uint32_t t) { rtos_ms += t; }
static uint32_t ulTaskNotifyTake(BaseType_t clear, uint32_t t) { rtos_ms += t; return 0; }
static void vTaskNotifyGiveFromISR(TaskHandle_t t, BaseType_t *w) {}
static void xTaskNotifyGive(TaskHandle_t t) {}
#define portYIELD_FROM_ISR(w) ((void)(w))

#include "../wifi/nwp.c"

/* the interrupts nwp.c touches */
void irq_attach(unsigned id, void (*fn)(void), unsigned prio, enum irq_trigger trigger) {}
void irq_detach(unsigned id) {}
void irq_enable(unsigned id, int on) {}

/* the host driver: sl_Start with a callback returns at once; the
 * init-complete comes when the driver's work runs (from nwp_sync_wait),
 * after @answer_ms, or never (answer_ms < 0) */
static P_INIT_CALLBACK cb;
static int answer_ms, start_error, started_at;
static long role = 2;                   /* ROLE_STA */

/* without a callback the driver itself waits for the init-complete, for
 * ever (SL_DRV_SYNC_OBJ_WAIT_FOREVER: nwp_sync_wait(obj, 0xFFFFFFFF)) */
static volatile uint32_t sync_obj;
static int sync_waiting;

_i16 sl_Start(const void *pIfHdl, _i8 *pDevName, const P_INIT_CALLBACK pInitCallBack)
{
    if (start_error)
        return start_error;
    started_at = rtos_ms;
    if (!pInitCallBack) {
        sync_waiting = 1;
        nwp_sync_wait(&sync_obj, 0xFFFFFFFFu);
        sync_waiting = 0;
        return (_i16)role;
    }
    cb = pInitCallBack;
    return 0;
}

void tiDriverSpawnCallback(void)
{
    if (answer_ms < 0 || rtos_ms - started_at < (uint32_t)answer_ms)
        return;
    if (cb) {
        P_INIT_CALLBACK f = cb;

        cb = 0;
        f((_u32)role, 0);
    } else if (sync_waiting) {
        sync_obj++;
    }
}
_SlNonOsRetVal_t _SlNonOsHandleSpawnTask(void) { return 0; }

int main(void)
{
    /* answers at once and late (but in time): the role */
    answer_ms = 0;
    rtos_ms = 0;
    CHECK(cb == 0);
    CHECK_EQ(nwp_start(NWP_START_MS), 2);
    CHECK(rtos_ms < 10);
    answer_ms = NWP_START_MS - 100;
    rtos_ms = 0;
    CHECK_EQ(nwp_start(NWP_START_MS), 2);

    /* never answers (left stuck by the program before): the time-out,
     * not a wait for ever, and an E line */
    answer_ms = -1;
    rtos_ms = 0;
    host_text_clear();
    CHECK_EQ(nwp_start(NWP_START_MS), NWP_START_TIMEOUT);
    CHECK(rtos_ms >= NWP_START_MS && rtos_ms < NWP_START_MS + 10);
    CHECK(host_text_has("no init-complete"));

    /* answers with an error status: passed on */
    answer_ms = 0;
    role = -4110;
    CHECK_EQ(nwp_start(NWP_START_MS), -4110);
    role = 2;

    /* the driver refuses the start: passed on, no wait */
    start_error = -2018;
    rtos_ms = 0;
    CHECK_EQ(nwp_start(NWP_START_MS), -2018);
    CHECK_EQ(rtos_ms, 0);
    return check_done("test_nwp");
}
