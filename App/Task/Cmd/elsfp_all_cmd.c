#include "elsfp_all_cmd.h"
#include "laser_cmd.h"
#include "platform_log.h"
#include "shared_data.h"
#include "msm_core.h"
#include <inttypes.h>

static SharedSnapshot_t snapshot;

static bool ReadSnapshot(void)
{
    if (SharedData_GetSnapshot(&snapshot)) { return true; }
    debug_printf("[CMD] shared data unavailable\r\n");
    return false;
}

static void PrintModule(void)
{
    if (!snapshot.module.published) {
        debug_printf("[CMD] module: not published\r\n");
        return;
    }
    debug_printf("[CMD] MSM=%s seq=%" PRIu32 " power=%u\r\n",
                 MsmCore_StateName((MsmState_t)snapshot.module.state),
                 snapshot.module.broadcast_sequence, (unsigned)snapshot.module.power);
}

void ElsfpAllCmd_Status(void)
{
    if (!ReadSnapshot()) { return; }
    PrintModule();
    for (uint8_t lane=0; lane<LASER_LANE_COUNT; ++lane) {
        LaserCmd_PrintLane(lane,&snapshot.laser[lane]);
    }
    debug_printf("[CMD] Thermal: available=0x%02X\r\n",
                 (unsigned)snapshot.thermal.available_mask);
    for (uint8_t index = 0U; index < THERMAL_TEC_COUNT; ++index) {
        debug_printf("[CMD] TEC%u: temp=%" PRId32 " mdegC current=%" PRId32 " mA\r\n",
                     (unsigned)index + 1U,
                     snapshot.thermal.tec_temperature_mdegC[index],
                     snapshot.thermal.tec_current_mA[index]);
    }
    debug_printf("[CMD] Module temperature=%" PRId32 " mdegC\r\n",
                 snapshot.thermal.module_temperature_mdegC);
    debug_printf("[CMD] Fault: reported=%u latched=0x%08" PRIX32 "\r\n",
                 (unsigned)snapshot.fault.reported, snapshot.fault.latched_bits);
}
