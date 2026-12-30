; What lli runs, see run_program.cmake.  exit does not return to lli, so it
; never frees the code of the program while tasks can still be running it
declare i32 @main(i32, ptr)
declare void @exit(i32) noreturn

define i32 @lli_entry(i32 %argc, ptr %argv) {
  %result = call i32 @main(i32 %argc, ptr %argv)
  call void @exit(i32 %result)
  unreachable
}
