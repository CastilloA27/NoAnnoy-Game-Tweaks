//! The library's one export. The mod itself is C++ (`noannoy.cpp` and the four parts' folders), compiled by build.rs.
use std::ffi::c_void;

unsafe extern "C" {
    fn mod_entry(host: *const c_void, callbacks: *mut c_void) -> bool;
}

/// # Safety
/// PengVIn calls this once with its host table and the callbacks to fill in; the C++ side checks both.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn pengvin_mod_entry(host: *const c_void, callbacks: *mut c_void) -> bool {
    unsafe { mod_entry(host, callbacks) }
}
