#include "WorldSociety.h"
#include "MonitoringSnapshot.h"
#include <iostream>

int main()
{
    WorldSociety society;
    society.Reset(123);
    const std::string session = "test-\"\\\n";
    std::cout << MonitoringSnapshot::Serialize(society, false, 18446744073709551615ull, session, 1) << '\n';
    for (int i = 0; i < 600; ++i)
    {
        society.Update(.1f);
    }
    std::cout << MonitoringSnapshot::Serialize(society, true, 18446744073709551615ull, session, 2) << '\n';
    society.SetProjectEnded(true);
    for (int i = 0; i < 160; ++i)
    {
        society.Update(.1f);
    }
    society.RecoverAtHospital({136, 70});
    std::cout << MonitoringSnapshot::Serialize(society, false, 18446744073709551615ull, session, 3,
                                              {"prototype.city_hospital", 480})
              << '\n';
}
