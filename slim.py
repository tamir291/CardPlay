"""Restrict the project-local M5GFX 0.3.1 board registry to Cardputer hardware."""
from pathlib import Path
p=Path('.pio/libdeps/adv/M5GFX/src/board_detect/m5/esp32s3.inl')
s=p.read_text()
a=s.index('\n',s.index('static const board_entry_t esp32s3_boards[] = {'))+1
b=s.index('  };',a)
keep=[line for line in s[a:b].splitlines(True) if '&desc_cardputer' in line]
assert len(keep)==2
p.write_text(s[:a]+''.join(keep)+s[b:])
det=p.parent/'generated/esp32s3_detector_order.hpp'
s=det.read_text()
assert '&cardputer_family_detector,' in s
det.write_text(''.join(line for line in s.splitlines(True) if not line.startswith('  &') or '&cardputer_family_detector,' in line))

# Neither internal nor external motion sensing is used by CardPlay. Remove
# the probes so the linker also drops the IMU firmware and unused drivers.
p=Path('.pio/libdeps/adv/M5Unified/src/M5Unified.inl')
s=p.read_text()
if 'if (cfg.internal_imu && In_I2C.isEnabled())' in s:
    a=s.index('    if (cfg.internal_imu && In_I2C.isEnabled())')
    b=s.index('    return port_a_used;',a)
    assert 'M5.Imu.begin(&M5.Ex_I2C)' in s[a:b] and b-a<800
    p.write_text(s[:a]+s[b:])
