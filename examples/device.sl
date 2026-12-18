// One read per sample, even when the first result is discarded.
fn relay(status: rx *i32, command: tx *i32): i32 {
    let stale = *status;
    let fresh = *status;
    *command = fresh;
    return fresh;
}
