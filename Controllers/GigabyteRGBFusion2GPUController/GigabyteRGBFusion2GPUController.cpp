/*---------------------------------------------------------*\
| GigabyteRGBFusion2GPUController.cpp                       |
|                                                           |
|   Driver for Gigabyte Aorus RGB Fusion 2 GPU              |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <chrono>
#include <thread>
#include "GigabyteRGBFusion2GPUController.h"
#include "LogManager.h"

using namespace std::chrono_literals;

static void SendMultiColorMode(i2c_smbus_interface* bus, rgb_fusion_dev_id dev, uint8_t zone, uint8_t mode, uint8_t speed, uint8_t brightness, uint8_t flag, RGBColor c0, RGBColor c1)
{
    uint8_t zone_pkt[8] = { RGB_FUSION2_GPU_REG_MODE, mode, speed, brightness, flag, (uint8_t)(zone + 1), 0x00, 0x00 };
    bus->i2c_write_block(dev, sizeof(zone_pkt), zone_pkt);

    uint8_t bank = (0xB0 + (zone * 4));
    for(uint8_t i = 0; i < 4; i++)
    {
        uint8_t pkt[8] = {
            (uint8_t)(bank + i), mode,
            (uint8_t)RGBGetRValue(c0), (uint8_t)RGBGetGValue(c0), (uint8_t)RGBGetBValue(c0),
            (uint8_t)RGBGetRValue(c1), (uint8_t)RGBGetGValue(c1), (uint8_t)RGBGetBValue(c1)
        };
        bus->i2c_write_block(dev, sizeof(pkt), pkt);
    }
}

RGBFusion2GPUController::RGBFusion2GPUController(i2c_smbus_interface* bus, rgb_fusion_dev_id dev, std::string dev_name)
{
    this->bus   = bus;
    this->dev   = dev;
    this->name  = dev_name;
}

RGBFusion2GPUController::~RGBFusion2GPUController()
{

}

std::string RGBFusion2GPUController::GetDeviceLocation()
{
    std::string return_string(bus->info.device_name);
    char addr[5];
    snprintf(addr, 5, "0x%02X", dev);
    return_string.append(", address ");
    return_string.append(addr);
    return("I2C: " + return_string);
}

std::string RGBFusion2GPUController::GetDeviceName()
{
    return(name);
}

void RGBFusion2GPUController::SaveConfig()
{
    uint8_t data_pkt[8] = { 0xAA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    bus->i2c_write_block(dev, sizeof(data_pkt), data_pkt);
}

void RGBFusion2GPUController::SetMode(uint8_t zone, uint8_t mode, fusion2_config zone_config, uint8_t mystery_flag)
{
    if(zone < 4)
    {
        this->zone_color[zone] = zone_config.colors[0];
    }

    uint8_t zone_pkt[8] = { RGB_FUSION2_GPU_REG_MODE, mode, zone_config.speed, zone_config.brightness, mystery_flag, (uint8_t)(zone + 1), 0x00, 0x00 };
    bus->i2c_write_block(dev, sizeof(zone_pkt), zone_pkt);

    uint8_t zone_pkt2[8] = { 0 };
    switch(zone)
    {
        case 0:
        case 1:
            zone_pkt2[0] = RGB_FUSION2_GPU_REG_COLOR_LEFT_MID;
            zone_pkt2[1] = mode;
            zone_pkt2[2] = (uint8_t)RGBGetRValue(this->zone_color[0]);
            zone_pkt2[3] = (uint8_t)RGBGetGValue(this->zone_color[0]);
            zone_pkt2[4] = (uint8_t)RGBGetBValue(this->zone_color[0]);
            zone_pkt2[5] = (uint8_t)RGBGetRValue(this->zone_color[1]);
            zone_pkt2[6] = (uint8_t)RGBGetGValue(this->zone_color[1]);
            zone_pkt2[7] = (uint8_t)RGBGetBValue(this->zone_color[1]);
            break;
        case 2:
            zone_pkt2[0] = RGB_FUSION2_GPU_REG_COLOR_RIGHT;
            zone_pkt2[1] = mode;
            zone_pkt2[2] = (uint8_t)RGBGetRValue(this->zone_color[2]);
            zone_pkt2[3] = (uint8_t)RGBGetGValue(this->zone_color[2]);
            zone_pkt2[4] = (uint8_t)RGBGetBValue(this->zone_color[2]);
            break;
        default:
            zone_pkt2[0] = RGB_FUSION2_GPU_REG_COLOR;
            zone_pkt2[1] = (uint8_t)RGBGetRValue(zone_config.colors[0]);
            zone_pkt2[2] = (uint8_t)RGBGetGValue(zone_config.colors[0]);
            zone_pkt2[3] = (uint8_t)RGBGetBValue(zone_config.colors[0]);
            zone_pkt2[4] = (uint8_t)(zone + 1);
            break;
    }
    bus->i2c_write_block(dev, sizeof(zone_pkt2), zone_pkt2);
}

void RGBFusion2GPUController::SetZone(uint8_t zone, uint8_t mode, fusion2_config zone_config)
{
    uint8_t mystery_flag = 0x00;
    RGBColor red   = ToRGBColor(255, 0, 0);
    RGBColor green = ToRGBColor(0, 255, 0);

    switch(mode)
    {
        case RGB_FUSION2_GPU_MODE_STATIC:
            SetMode(zone, mode, zone_config, mystery_flag);
            break;

        case RGB_FUSION2_GPU_MODE_BREATHING:
            zone_config.brightness = RGB_FUSION2_GPU_BRIGHTNESS_MAX;
            SetMode(zone, mode, zone_config, mystery_flag);
            break;

        case RGB_FUSION2_GPU_MODE_COLOR_CYCLE:
            // TEST: hidden mode 0x0C (Red + Green)
            SendMultiColorMode(bus, dev, zone, 0x0C, zone_config.speed, zone_config.brightness, 0x02, red, green);
            break;

        case RGB_FUSION2_GPU_MODE_GRADIENT:
            // TEST: Gradient (0x05) with Red + Green color bank
            SendMultiColorMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_GRADIENT, zone_config.speed, zone_config.brightness, 0x08, red, green);
            break;

        case RGB_FUSION2_GPU_MODE_FLASHING:
            // TEST: hidden mode 0x09 (Red + Green)
            SendMultiColorMode(bus, dev, zone, 0x09, zone_config.speed, zone_config.brightness, 0x02, red, green);
            break;

        case RGB_FUSION2_GPU_MODE_DUAL_FLASHING:
            // TEST: hidden mode 0x0A (Red + Green)
            SendMultiColorMode(bus, dev, zone, 0x0A, zone_config.speed, zone_config.brightness, 0x02, red, green);
            break;

        case RGB_FUSION2_GPU_MODE_WAVE:
            // TEST: Wave (0x07) with Red + Green color bank
            SendMultiColorMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_WAVE, zone_config.speed, zone_config.brightness, 0x02, red, green);
            break;

        case RGB_FUSION2_GPU_MODE_COLOR_SHIFT:
            {
                mystery_flag = zone_config.numberOfColors;
                uint8_t zone_pkt[8] = { RGB_FUSION2_GPU_REG_MODE, mode, zone_config.speed, zone_config.brightness, mystery_flag, (uint8_t)(zone + 1), 0x00, 0x00 };
                bus->i2c_write_block(dev, sizeof(zone_pkt), zone_pkt);

                uint8_t bank = (0xB0 + (zone * 4));
                uint8_t zone_pktA[8] = { (uint8_t)bank, mode, (uint8_t)RGBGetRValue(zone_config.colors[0]), (uint8_t)RGBGetGValue(zone_config.colors[0]), (uint8_t)RGBGetBValue(zone_config.colors[0]), (uint8_t)RGBGetRValue(zone_config.colors[1]), (uint8_t)RGBGetGValue(zone_config.colors[1]), (uint8_t)RGBGetBValue(zone_config.colors[1]) };
                bus->i2c_write_block(dev, sizeof(zone_pktA), zone_pktA);
                uint8_t zone_pktB[8] = { (uint8_t)(bank + 1), mode, (uint8_t)RGBGetRValue(zone_config.colors[2]), (uint8_t)RGBGetGValue(zone_config.colors[2]), (uint8_t)RGBGetBValue(zone_config.colors[2]), (uint8_t)RGBGetRValue(zone_config.colors[3]), (uint8_t)RGBGetGValue(zone_config.colors[3]), (uint8_t)RGBGetBValue(zone_config.colors[3]) };
                bus->i2c_write_block(dev, sizeof(zone_pktB), zone_pktB);
                uint8_t zone_pktC[8] = { (uint8_t)(bank + 2), mode, (uint8_t)RGBGetRValue(zone_config.colors[4]), (uint8_t)RGBGetGValue(zone_config.colors[4]), (uint8_t)RGBGetBValue(zone_config.colors[4]), (uint8_t)RGBGetRValue(zone_config.colors[5]), (uint8_t)RGBGetGValue(zone_config.colors[5]), (uint8_t)RGBGetBValue(zone_config.colors[5]) };
                bus->i2c_write_block(dev, sizeof(zone_pktC), zone_pktC);
                uint8_t zone_pktD[8] = { (uint8_t)(bank + 3), mode, (uint8_t)RGBGetRValue(zone_config.colors[6]), (uint8_t)RGBGetGValue(zone_config.colors[6]), (uint8_t)RGBGetBValue(zone_config.colors[6]), (uint8_t)RGBGetRValue(zone_config.colors[7]), (uint8_t)RGBGetGValue(zone_config.colors[7]), (uint8_t)RGBGetBValue(zone_config.colors[7]) };
                bus->i2c_write_block(dev, sizeof(zone_pktD), zone_pktD);
            }
            break;

        case RGB_FUSION2_GPU_MODE_TRICOLOR:
            // FIXED: no black gaps — fills all 8 slots with Color 0 & Color 1 (or Red/Green)
            SendMultiColorMode(bus, dev, zone, mode, zone_config.speed, zone_config.brightness, 0x08, zone_config.colors[0], zone_config.colors[1]);
            break;

        default:
            LOG_TRACE("[%s] Mode %02d not found", "fusion2 gpu", mode);
            break;
    }
}
