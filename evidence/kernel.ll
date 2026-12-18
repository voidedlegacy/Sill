; ModuleID = '<stdin>'
source_filename = "<string>"

; Function Attrs: nofree norecurse nosync nounwind memory(argmem: read)
define i32 @mix(ptr readonly captures(none) %a0, i32 %a1) local_unnamed_addr #0 {
entry:
  %v2 = load i32, ptr %a0, align 4
  %v93 = icmp sgt i32 %a1, 0
  br i1 %v93, label %v4.lr.ph, label %v5

v4.lr.ph:                                         ; preds = %entry
  %v12 = getelementptr i8, ptr %a0, i64 4
  %v13 = load i32, ptr %v12, align 4
  %v16 = getelementptr i8, ptr %a0, i64 8
  %v17 = load i32, ptr %v16, align 4
  br label %v4

v4:                                               ; preds = %v4.lr.ph, %v4
  %s3.05 = phi i32 [ 0, %v4.lr.ph ], [ %v20, %v4 ]
  %s2.04 = phi i32 [ %v2, %v4.lr.ph ], [ %v18, %v4 ]
  %v14 = mul i32 %v13, %s2.04
  %v18 = add i32 %v14, %v17
  %v20 = add nuw nsw i32 %s3.05, 1
  %v9 = icmp slt i32 %v20, %a1
  br i1 %v9, label %v4, label %v5

v5:                                               ; preds = %v4, %entry
  %s2.0.lcssa = phi i32 [ %v2, %entry ], [ %v18, %v4 ]
  ret i32 %s2.0.lcssa
}

attributes #0 = { nofree norecurse nosync nounwind memory(argmem: read) }
