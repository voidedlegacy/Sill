record Mixed { a: i32, b: i64, c: i32 }
fn update(p: edit *Mixed, delta: i64): i64 {
    let q = &(*p).b;
    *q = *q + delta;
    return *q;
}
fn alias_test(a: read *i32, b: edit *i32): i32 {
    let first = *a;
    *b = first + 1;
    return *a;
}
fn factorial(n: i32): i32 {
    if n <= 1 { return 1; }
    return n * factorial(n - 1);
}
