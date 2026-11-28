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

static void SendBankMode(i2c_smbus_interface* bus, rgb_fusion_dev_id dev, uint8_t zone, uint8_t hw_mode, const fusion2_config& zone_config, uint8_t flag)
{
    uint8_t count = zone_config.numberOfColors;
    if(count == 0) count = 1;
    if(count > 8)  count = 8;

    RGBColor tiled[8];
    for(uint8_t i = 0; i < 8; i++)
    {
        tiled[i] = zone_config.colors[i % count];
    }

    uint8_t zone_pkt[8] = { RGB_FUSION2_GPU_REG_MODE, hw_mode, zone_config.speed, zone_config.brightness, flag, (uint8_t)(zone + 1), 0x00, 0x00 };
    bus->i2c_write_block(dev, sizeof(zone_pkt), zone_pkt);

    uint8_t bank = (uint8_t)(0xB0 + (zone * 4));
    for(uint8_t i = 0; i < 4; i++)
    {
        RGBColor cA = tiled[i * 2];
        RGBColor cB = tiled[i * 2 + 1];
        uint8_t pkt[8] = {
            (uint8_t)(bank + i), hw_mode,
            (uint8_t)RGBGetRValue(cA), (uint8_t)RGBGetGValue(cA), (uint8_t)RGBGetBValue(cA),
            (uint8_t)RGBGetRValue(cB), (uint8_t)RGBGetGValue(cB), (uint8_t)RGBGetBValue(cB)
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
            {
                uint8_t zone_pkt[8] = { RGB_FUSION2_GPU_REG_MODE, mode, zone_config.speed, zone_config.brightness, mystery_flag, (uint8_t)(zone + 1), 0x00, 0x00 };
                bus->i2c_write_block(dev, sizeof(zone_pkt), zone_pkt);
            }
            break;

        case RGB_FUSION2_GPU_MODE_GRADIENT:
            SetMode(zone, mode, zone_config, 0x08);
            break;

        case RGB_FUSION2_GPU_MODE_FLASHING:
        case RGB_FUSION2_GPU_MODE_DUAL_FLASHING:
        case RGB_FUSION2_GPU_MODE_WAVE:
            SetMode(zone, mode, zone_config, mystery_flag);
            break;

        case RGB_FUSION2_GPU_MODE_COLOR_SHIFT:
            SendBankMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_COLOR_SHIFT, zone_config, zone_config.numberOfColors);
            break;

        case RGB_FUSION2_GPU_MODE_TRICOLOR:
            SendBankMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_TRICOLOR, zone_config, 0x08);
            break;

        case RGB_FUSION2_GPU_MODE_TRICOLOR_EXACT:
            SendBankMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_TRICOLOR, zone_config, zone_config.numberOfColors);
            break;

        case RGB_FUSION2_GPU_MODE_GRADIENT_MULTI:
            SendBankMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_GRADIENT, zone_config, zone_config.numberOfColors);
            break;

        case RGB_FUSION2_GPU_MODE_WAVE_MULTI:
            SendBankMode(bus, dev, zone, RGB_FUSION2_GPU_MODE_WAVE, zone_config, zone_config.numberOfColors);
            break;

        case RGB_FUSION2_GPU_MODE_HIDDEN_09:
        case RGB_FUSION2_GPU_MODE_HIDDEN_0A:
        case RGB_FUSION2_GPU_MODE_HIDDEN_0C:
        case RGB_FUSION2_GPU_MODE_HIDDEN_0D:
        case RGB_FUSION2_GPU_MODE_HIDDEN_0E:
        case RGB_FUSION2_GPU_MODE_HIDDEN_0F:
        case RGB_FUSION2_GPU_MODE_HIDDEN_10:
            SendBankMode(bus, dev, zone, mode, zone_config, zone_config.numberOfColors);
            break;

        default:
            LOG_TRACE("[%s] Mode %02d not found", "fusion2 gpu", mode);
            break;
    }
}
