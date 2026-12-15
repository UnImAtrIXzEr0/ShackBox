//! The AX.25 frame check sequence: CRC-16/X.25 (reflected poly 0x8408,
//! init 0xFFFF, final complement), sent low byte first.

pub fn crc16_x25(data: &[u8]) -> u16 {
    let mut crc: u16 = 0xFFFF;
    for &b in data {
        crc ^= b as u16;
        for _ in 0..8 {
            crc = if crc & 1 != 0 {
                (crc >> 1) ^ 0x8408
            } else {
                crc >> 1
            };
        }
    }
    !crc
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn check_value() {
        // The catalogue check value for CRC-16/X.25.
        assert_eq!(crc16_x25(b"123456789"), 0x906E);
    }
}
