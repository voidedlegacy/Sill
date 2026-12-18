; ModuleID = '<string>'
source_filename = "<string>"

define i32 @relay(ptr %a0, ptr %a1) {
entry:
  %s0 = alloca ptr, align 8
  %s1 = alloca ptr, align 8
  %s2 = alloca i32, align 4
  %s3 = alloca i32, align 4
  store ptr %a0, ptr %s0, align 8
  store ptr %a1, ptr %s1, align 8
  %v0 = load ptr, ptr %s0, align 8
  %v1 = load volatile i32, ptr %v0, align 4
  store i32 %v1, ptr %s2, align 4
  %v2 = load ptr, ptr %s0, align 8
  %v3 = load volatile i32, ptr %v2, align 4
  store i32 %v3, ptr %s3, align 4
  %v4 = load ptr, ptr %s1, align 8
  %v5 = load i32, ptr %s3, align 4
  store volatile i32 %v5, ptr %v4, align 4
  %v6 = load i32, ptr %s3, align 4
  ret i32 %v6
}
