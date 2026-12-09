#pragma once

class ThermostatController
{
private:
    float target_temperature;
    float hysteresis;
    bool heater_enabled = false;

public:
    ThermostatController(
        float target_temperature,
        float hysteresis
    );

    bool update(float temperature);
    void reset();
    bool is_heating() const;

    void set_target_temperature(float temperature);
    float get_target_temperature() const;
};