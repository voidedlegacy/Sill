record Pair { x: i32, y: i32 }
extern fn putchar(c: i32): i32;
fn advance(p: edit *Pair, limit: i32): i32 {
    while (*p).x < limit {
        (*p).x = (*p).x + (*p).y;
    }
    return (*p).x;
}
fn main(): i32 {
    var p = Pair(1, 2);
    if advance(&p, 65) == 65 {
        putchar(p.x);
        putchar(10);
        return 0;
    } else {
        return 1;
    }
}
