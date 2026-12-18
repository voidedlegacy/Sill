record State { seed: i32, factor: i32, offset: i32 }
fn mix(p: read *State, n: i32): i32 {
    var x = (*p).seed;
    var i = 0;
    while i < n {
        x = x * (*p).factor + (*p).offset;
        i = i + 1;
    }
    return x;
}
