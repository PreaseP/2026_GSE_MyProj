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
}
