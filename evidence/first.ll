; ModuleID = '<string>'
source_filename = "<string>"

%Pair = type { i32, i32 }

define i32 @advance(ptr %a0, i32 %a1) {
entry:
  %s0 = alloca ptr, align 8
  %s1 = alloca i32, align 4
  store ptr %a0, ptr %s0, align 8
  store i32 %a1, ptr %s1, align 4
  br label %v0

v0:                                               ; preds = %v1, %entry
  %v4 = load ptr, ptr %s0, align 8
  %v5 = getelementptr %Pair, ptr %v4, i32 0, i32 0
  %v6 = load i32, ptr %v5, align 4
  %v7 = load i32, ptr %s1, align 4
  %v8 = icmp slt i32 %v6, %v7
  br i1 %v8, label %v1, label %v2

v1:                                               ; preds = %v0
  %v9 = load ptr, ptr %s0, align 8
  %v10 = getelementptr %Pair, ptr %v9, i32 0, i32 0
  %v11 = load ptr, ptr %s0, align 8
  %v12 = getelementptr %Pair, ptr %v11, i32 0, i32 0
  %v13 = load i32, ptr %v12, align 4
  %v14 = load ptr, ptr %s0, align 8
  %v15 = getelementptr %Pair, ptr %v14, i32 0, i32 1
  %v16 = load i32, ptr %v15, align 4
  %v17 = add i32 %v13, %v16
  store i32 %v17, ptr %v10, align 4
  br label %v0

v2:                                               ; preds = %v0
  %v18 = load ptr, ptr %s0, align 8
  %v19 = getelementptr %Pair, ptr %v18, i32 0, i32 0
  %v20 = load i32, ptr %v19, align 4
  ret i32 %v20
}

define i32 @main() {
entry:
  %s0 = alloca %Pair, align 8
  %v0 = insertvalue %Pair poison, i32 1, 0
  %v1 = insertvalue %Pair %v0, i32 2, 1
  store %Pair %v1, ptr %s0, align 4
  %v6 = call i32 @advance(ptr %s0, i32 65)
  %v7 = icmp eq i32 %v6, 65
  br i1 %v7, label %v3, label %v4

v3:                                               ; preds = %entry
  %v8 = getelementptr %Pair, ptr %s0, i32 0, i32 0
  %v9 = load i32, ptr %v8, align 4
  %v10 = call i32 @putchar(i32 %v9)
  %v11 = call i32 @putchar(i32 10)
  ret i32 0

v4:                                               ; preds = %entry
  ret i32 1
}

declare i32 @putchar(i32)
