const fn table() -> [u32; 256] {
    let mut t = [0; 256];
    let mut i = 0;
    while i < 256 {
        let mut h = (i as u32) << 24;
        let mut j = 0;
        while j < 8 {
            h = (h << 1) ^ if h >> 31 != 0 { 0x04c11db7 } else { 0 };
            j += 1;
        }
        t[i] = h;
        i += 1;
    }
    t
}
const TABLE: [u32; 256] = table();
fn crc(data: &[u8]) -> u32 {
    !data.iter().fold(u32::MAX, |h, &b| {
        (h << 8) ^ TABLE[((h >> 24) as u8 ^ b) as usize]
    })
}

/// # Safety
/// Non-null data must be readable and immutable for len bytes in one allocation.
/// No retention, allocation or shared mutable state. Null or oversized input returns 0.
#[no_mangle]
pub unsafe extern "C" fn icarus_crc(data: *const u8, len: usize) -> u32 {
    if data.is_null() || len > isize::MAX as usize {
        return 0;
    }
    // SAFETY: caller provides the range and the size was checked above.
    crc(unsafe { std::slice::from_raw_parts(data, len) })
}
#[test]
fn vectors() {
    assert_eq!(crc(b""), 0);
    assert_eq!(crc(b"123456789"), 0xfc891918);
    // SAFETY: null is explicitly accepted.
    assert_eq!(unsafe { icarus_crc(std::ptr::null(), 1) }, 0);
}
