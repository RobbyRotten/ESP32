#include <cmath>
#include "thermostat_controller.h"

void ThermostatController::set_target_temperature(float temperature)
{
    target_temperature = temperature;
}

bool ThermostatController::is_heating() const
{
    return heater_enabled;
}

float ThermostatController::get_target_temperature() const
{
    return target_temperature;
}

void ThermostatController::reset()
{
    heater_enabled = false;
}

ThermostatController::ThermostatController(
    float target_temperature,
    float hysteresis
)
    : target_temperature(target_temperature),
      hysteresis(hysteresis)
{
}

bool ThermostatController::update(float temperature)
{
    if (!std::isfinite(temperature))
    {
        reset();
        return heater_enabled;
    }

    if (temperature <= target_temperature - hysteresis)
    {
        heater_enabled = true;
    }
    else if (temperature >= target_temperature + hysteresis)
    {
        heater_enabled = false;
    }

    return heater_enabled;
}