# Vela 鍐呭瓨涓庢寚閽堟ā鍨嬶紙typed raw pointers 瀹屾暣鍒囩墖锛?
鏈枃鎻忚堪**褰撳墠鎻愪氦宸茬粡瀹炵幇**鐨?typed raw pointer 鍒囩墖锛屼互鍙婂畬鏁村唴瀛樻ā鍨嬬殑鐩爣
杈圭晫銆傚畠涓嶆槸瀹屾暣鍐呭瓨妯″瀷锛歚&T`/`&mut T` 鍊熺敤銆佺敓鍛藉懆鏈?NLL銆乣Drop`銆佸甫杩愯鏃?provenance/杈圭晫妫€鏌ョ殑鎸囬拡銆佸師瀛愭搷浣滀笌鍒囩墖瑙嗗浘閮藉湪绗?7 鑺傞€愭潯鍒楀嚭銆傛湰鍒囩墖鏄?task-25 鐨勭涓€闃舵锛氭妸鍏堝墠鐨勨€滄爣閲忕帺鍏峰垏鐗団€濊ˉ鎴愮郴缁熺骇鐨勪竴绛夋寚閽堟ā鍨嬶紝浣嗕笉澹扮О
宸插畬鎴愬畨鍏ㄥ紩鐢?鍊熺敤妫€鏌ワ紝鏇翠笉寰楁嵁姝ゅ０绉版瘮 Rust 瀹夊叏鎴栫敓浜ф垚鐔熴€?
**褰撳墠鐘舵€侊紙branch `team/ptr-model`锛屽熀浜?main `7a21b21`锛?026-12-29锛?*锛歵yped
raw pointers 瑕嗙洊 `bool`銆乣f32`銆乣str`銆乻truct銆乪num銆乣Array[T,N]`锛堝惈 struct
鏁扮粍锛夈€佸祵濂楁寚閽堜笌鍑芥暟绫诲瀷 pointee锛沗ptr_addr_of(_mut)` 鏀寔鍙橀噺銆佸祵濂?struct
瀛楁涓庢暟缁勫厓绱狅紝`ptr_addr_of_mut` 寮哄埗 `mut` 缁戝畾妫€鏌ワ紱鏂板 typed
`alloc_value`/`alloc_array`銆乣ptr_realloc`銆乣ptr_free`銆乣ptr_null`銆?`ptr_cast`銆乣ptr_is_aligned`銆乣ptr_from_int`銆乣ptr_memcpy`/`ptr_memmove`锛?`ptr_store` 瀵?`int鈫抜32/u8` 鍋氳繍琛屾湡鑼冨洿妫€鏌ワ紱娉涘瀷鍑芥暟/缁撴瀯鍙惡甯︽寚閽堬紱鎵€鏈?鍘熻浠嶅彧鍦?unsafe 涓婁笅鏂囧彲鐢紝瑙ｉ噴鍣ㄤ粛 native-only銆傛暟缁?`str`/`bytes` 鍒囩墖
瑙嗗浘銆佸€熺敤銆佺敓鍛藉懆鏈熴€乸rovenance 涓庤繍琛屾湡杈圭晫/UB 妫€娴嬩粛鏈疄鐜帮紱`std.mem` 鐨?瑁?`int` 鍦板潃 API 浠嶆槸宸茬煡鐨勫畨鍏ㄨ竟鐣岀己鍙ｏ紙瑙?搂7.8锛夈€侰 杩愯鏃跺凡鍦?P0 鍒犻櫎锛?`std.mem` 鐨勬爣閲?typed 鍒嗛厤鍖呰缁忓畨鍏?`std.sys` 璋冪敤 LLVM 鐢熸垚鐨?`vl$ptr_*`
helper锛宍runtime/vela_llvm_runtime.c` 涓嶅瓨鍦ㄣ€?
## 1. 涓轰粈涔堜笉鏄?`int` 鍖呰

鏈垏鐗囨柊澧炶瑷€绾х殑**绫诲瀷鍖栧師濮嬫寚閽堢被鍨?*锛宲ointee 鍙互鏄細

```vela
*mut int / *const int        # 64-bit 鏁存暟
*mut i32 / *const i32        # 32-bit 鏈夌鍙峰瓨鍌?*mut u8  / *const u8         # 8-bit 鏃犵鍙峰瓨鍌?*mut float / *const float    # 64-bit 娴偣
*mut bool / *const bool      # 1 瀛楄妭甯冨皵瀛樺偍
*mut f32 / *const f32        # 32-bit 娴偣瀛樺偍锛堣涓?float锛屽啓鍏ユ敹绐勶級
*mut str / *const str        # 16 瀛楄妭 { ptr, i64 } 瑙嗗浘鍊?*mut S / *const S            # struct锛堝惈宓屽 struct / 鎸囬拡瀛楁锛?*mut E / *const E            # enum锛坱agged 鍧楋級
*mut Array[T, N]             # 鍏冪礌鍐呰仈锛宻tride 涓?N * sizeof(T)
*mut *mut T / *const *const T  # 宓屽鎸囬拡
*mut (int) -> int / *const ... # 鍑芥暟鍊硷紙closure 璁板綍鎸囬拡锛?```

鎸囬拡鏄嫭绔嬬被鍨嬶紝涓嶈兘涓?`int` 浜掔浉璧嬪€硷紱绠楁湳/姣旇緝杩愮畻绗﹀鎸囬拡鍦?*妫€鏌ュ櫒**鐩存帴
鎷掔粷锛坄+ - == <` 绛夛級锛涢噴鏀炬垨杞垚鏁存暟蹇呴』鏄惧紡鍐?`ptr_to_int`/`ptr_from_int`锛?鑰?load/store/offset/鍙栧湴鍧€/alloc/cast/memcpy/realloc 绛夐兘蹇呴』鍐欏湪 `unsafe def`
鎴?`unsafe { ... }` 閲屻€傚畨鍏ㄥ嚱鏁板彲浠ュ０鏄庛€佸鍒躲€佷紶閫掋€佽繑鍥炴寚閽堬紙涓嶉€忔槑鍙ユ焺锛夛紝
浣嗘棤娉曡銆佸啓銆佺Щ鍔ㄦ垨鍙栧湴鍧€銆?
鍙傝€冨璞′笌鍙栬垗锛?*Rust** `*const T`/`*mut T` 鐨勬嫾鍐欍€乣unsafe` 杈圭晫銆佽В寮曠敤鏄?unsafe 鍚堝悓銆佹寚閽堢畻鏈寜鍏冪礌姝ラ暱銆佸悓涓€鍒嗛厤鍐呭悎娉曪紱**C/C++ ABI** 鏈哄櫒瀛楁寚閽堛€?`extern c` 鍙傛暟/杩斿洖鍊煎彲涓?typed pointer锛?*LLVM** GEP/甯冨眬涓?`memcpy`/`memmove`
璇箟锛?*Python ctypes/memoryview** 鐨勨€滃湴鍧€ + 鏄惧紡闀垮害 + 鍏冪礌绫诲瀷鈥濆垎绂伙紱
`align_of`/`is_null` 閲囩敤 Rust 甯歌瘑銆傛病鏈夌収鎼?Rust 鐨?lifetime 璇硶锛堟湭瀹炵幇锛夈€?
## 2. 绫诲瀷琛ㄧず涓庡竷灞€锛堢紪璇戝櫒瀹炵幇浜嬪疄锛?
- 绫诲瀷琛ㄤ粛涓?8-word 璁板綍锛氭寚閽堢被鍨?`kind=1`銆乣base=intern("*const"|"*mut")`锛?  pointee 鐨?type 绱㈠紩鍦?word 5锛坄ty_ptr_elem`锛夈€?- packed kind锛歚K_PTR`锛?3锛夊湪浣?8 浣嶏紱bits 8..37 瀛?**pointee 鎻忚堪绗?id * 2 +
  mut 浣?*銆傛弿杩扮琛ㄥ湪 `mem` 鐨?`MEM_PTRD()`锛?,440,000锛宍PTRD_MAX`=16384 鏉★級锛?  姣忔潯瀛?*瀹屾暣鐨?pointee packed kind**锛屾寜鍊艰鑼冨寲銆俙ptr_pk(mem, pointee, mut)`
  杩斿洖瑙勮寖 id锛沗ptr_elem_pk(mem, packed)` 鍙栧洖 pointee packed kind銆?  杩欐牱 pointee 鍙互浠绘剰宓屽锛堝祵濂楁寚閽堛€乻truct 鏁扮粍銆佸嚱鏁扮被鍨嬶級鑰屼笉浼氳 30-bit
  payload 鎴柇锛涚浉鍚?pointee 绫诲瀷鍏变韩鍚屼竴 id锛屽洜姝?packed 鐩哥瓑浠嶇瓑浜庢寚閽堢被鍨?  锛坧ointee + mut锛夌浉绛夈€?- `ck_ptr_pointee_eq`锛氬嚱鏁扮被鍨?packed payload 鏄鍚嶇殑 type 绱㈠紩锛屽悓涓€绛惧悕鍐欐硶
  鍙兘涓嶅悓绱㈠紩锛涗綔涓?pointee 姣旇緝鏃舵寜鈥滃嚱鏁扮被鍨嬩竴鏃忊€濈浉绛夛紙涓?`ck_same_type` 瀵?  `K_FN` 鐨勬棦鏈夊鐞嗕竴鑷达級銆?- 杩愯鍊硷細鎸囬拡鏄満鍣ㄥ瓧鏍囬噺锛涜В閲婂櫒 cell 涓?LLVM slot 閮芥寜鏍囬噺瑁呰浇/澶嶅埗锛汱LVM
  `ll_type_of(K_PTR)` 鏄?`ptr`锛屽ぇ灏忎负 8銆?- 澶嶅悎 pointee 鐨?size/alignment 鍙栬嚜 **LLVM 鏁版嵁甯冨眬**锛堟柊鐗?shim
  `vshim_type_size`/`vshim_type_align`锛涙柊澧?`LLVMABIAlignmentOfType`銆?  `LLVMOffsetOfElement` 鐨?C 缁戝畾锛夛細struct 甯冨眬鍚?LLVM 鐨勫瓧娈靛榻愬～鍏咃紝鏋氫妇鏄?  tagged 鍧楋紝鏁扮粍鏄?`N * sizeof(elem)` 鍐呰仈銆俙ptr_size_of`/`ptr_align_of` 杩斿洖
  鐪熷疄 size/align锛坄int/float/ptr/fn`:8/8锛宍i32/f32`:4/4锛宍u8/bool`:1/1锛?  `str`:16/8锛夈€傛棫鍒囩墖鈥渁lign==sizeof鈥濈殑绠€鍖栧凡鍘绘帀銆?- `f32` 鏄瓨鍌?kind锛歚ptr_load` 璇?`*const f32` 杩斿洖 `float`锛堜笌 `Array[f32,N]`
  鍏冪礌璇诲彇涓€鑷达級锛宍ptr_store(*mut f32, float)` 鏀剁獎涓?32-bit锛沗ptr_addr_of` 鏁扮粍
  鍏冪礌缁欏嚭 `*mut f32`銆?- 鍑芥暟鍊?pointee锛歏ela 鐨勫嚱鏁板€兼槸涓€涓?closure 璁板綍鎸囬拡锛坉irect/closure/env 涓?  瀛楋級銆俙*mut (int)->int` 鐨?8 瀛楄妭 pointee 瀛?鍙栫殑鏄繖涓褰曟寚閽堬紱`ptr_load`
  缁撴灉鍙粦瀹氫负鍑芥暟绫诲瀷骞惰皟鐢ㄣ€?- 璇婃柇锛歚ck_type_name`/`ck_ty_text` 閫掑綊鎷煎嚭 `*mut S`銆乣*const Array[S, 2]` 绛?  瀹屾暣 pointee 鍚嶏紱鎸囬拡璧嬪€?鍙傛暟/杩斿洖鍊?瀛楁瀛樺偍鐨勯敊閰嶄俊鎭笉鍐嶅彧璇?"a raw
  pointer"銆?- 娉涘瀷锛歚gen_ty_key`/`gen_ty_key_self` 鎶婃寚閽堥敭鎷兼垚 `*mut$T`/`*const$T`锛堝惈閫掑綊
  pointee锛夛紝`gen_subst_type` 涓烘寚閽堝厠闅嗘浛鎹?pointee锛涘洜姝?  `*mut T` 鍙互鍑虹幇鍦ㄦ硾鍨嬪嚱鏁板弬鏁?杩斿洖銆佹硾鍨?struct 瀛楁涓庢樉寮忕被鍨嬪疄鍙備腑
  锛堟祴璇?`idp[*mut int]`銆乣read_via[int]`銆乣Holder[*mut int]`锛夈€?
## 3. `unsafe def` 涓庡畨鍏ㄨ竟鐣?
娌跨敤 task-13 鐨?FFI 瀹夊叏杈圭晫锛歚unsafe def`銆乣unsafe extern c def`銆?`unsafe { ... }`锛沗vm.unsd` 娣卞害琛ㄧず unsafe 涓婁笅鏂囥€傚畨鍏ㄤ笂涓嬫枃璋冪敤 `unsafe def`
琚?`ck_unsafe_call` 鎷掔粷銆?*鍏ㄩ儴 20 涓寚閽堝師璇?*锛坄is_ptr_builtin`锛夊悓鏍峰彧鍦?`vm.unsd > 0` 鏃跺厑璁革紝鍚﹀垯鏄被鍨嬮敊璇細

> `ptr_load`銆乣ptr_store`銆乣ptr_offset`銆乣ptr_eq`銆乣ptr_is_null`銆乣ptr_to_int`銆?> `ptr_size_of`銆乣ptr_align_of`銆乣ptr_addr_of`銆乣ptr_addr_of_mut`銆乣ptr_cast`銆?> `ptr_is_aligned`銆乣ptr_realloc`銆乣ptr_free`銆乣ptr_null`銆乣alloc_value`銆?> `alloc_array`銆乣ptr_from_int`銆乣ptr_memcpy`銆乣ptr_memmove`

瀹夊叏浠ｇ爜浠嶅彲锛氬０鏄?浼犻€?杩斿洖鎸囬拡鍙橀噺涓庡弬鏁帮紱璋冪敤 `std.mem` 鐨?`alloc_*`/`null_*`
鍖呰锛堝唴閮ㄥ彧鍙栧湴鍧€/鍒嗛厤锛屼笉瑙ｅ紩鐢級銆?*`ptr_cast` 涓?`ptr_from_int` 鏄?unsafe
鐨勬樉寮忚浆鎹紝涓嶅瓨鍦ㄥ畨鍏ㄧ殑 int鈫抰yped pointer 宸ュ巶**锛沗ptr_from_int` 鍙敤浜?FFI/
閲嶅缓宸茬煡鍦板潃锛屼吉閫犱换鎰忓湴鍧€浠嶆槸 unsafe 璋冪敤鑰呯殑璐ｄ换/娼滃湪 UB銆?
鎸囬拡璧嬪€艰鍒欙紙缁戝畾銆佽祴鍊笺€佸疄鍙傘€佽繑鍥炲€笺€乻truct 瀛楁 store 缁熶竴锛夛細
`*mut T 鈫?*const T` 鍏佽锛沗*const T 鈫?*mut T` 鎷掔粷锛堜俊鎭鏄庘€滃彧鏈?*mut T 鍙浆
*const T鈥濓級锛沺ointee 涓嶅悓鎷掔粷锛涙暣鏁板搴?娴偣瀹藉害浠嶆寜鏃㈡湁瑙勫垯鐩稿锛岀獎鍖栧瓨鍌ㄧ敱
`ptr_store` 杩愯鏈熸鏌ワ紙瑙?搂4锛夈€?
## 4. 鍘熻璇箟涓?unsafe 鍚堝悓

| 鍘熻 | 绫诲瀷瑙勫垯 | 璇箟 / 鍚堝悓 |
|---|---|---|
| `ptr_load(p)` | `p: *const T`/`*mut T`锛岃繑鍥?`T`锛坄f32` 杩斿洖 `float`锛?| 璇讳竴涓?`T`锛泂truct/enum/str 鎸夊€煎鍒跺埌缁撴灉妲斤紙涓嶄笌 pointee 鍒悕锛夛紱鏁扮粍杩斿洖鍏冪礌缂撳啿鍙ユ焺锛堟暟缁勫€兼湰韬槸鎸囬拡锛夛紱`u8` 闆舵墿灞曘€乣i32` 绗﹀彿鎵╁睍鍒?`int` |
| `ptr_store(p, v)` | `p: *mut T`锛宍v: T`锛沗*const` 鎷掔粷 | 鍐欎竴涓?`T`锛泂truct/enum/str 鎸夊€煎鍒讹紱鏁扮粍鎸?`N*sizeof(elem)` 瀛楄妭澶嶅埗锛堝唴閮ㄧ敤 memmove锛屾簮鍙噸鍙狅級锛沗int鈫抜32/u8` **杩愯鏈熻寖鍥存鏌?*锛堝悓绐勫寲缁戝畾锛岃秺鐣?panic锛夛紝`float鈫抐32` 鏀剁獎 |
| `ptr_offset(p, n)` | `n: int`锛涜繑鍥炲悓 mut 鎸囬拡 | 鎸?*鍏冪礌**姝ラ暱鍋忕Щ锛坰tride = `sizeof(T)` 鏉ヨ嚜 LLVM 甯冨眬锛屽惈 struct 濉厖锛夛紱绛変环瀛楄妭 GEP锛岃礋鍋忕Щ鍏佽锛涜秺鐣?涓€杩囧熬/婧㈠嚭鏄?unsafe 鍚堝悓锛堟湭鍋氳繍琛屾湡妫€鏌ワ級 |
| `ptr_eq(a, b)` | 涓や釜鎸囬拡锛宲ointee 鐩稿悓鍗冲彲锛坢ut 鍙笉鍚岋級锛涜繑鍥?bool | 鍦板潃鐩哥瓑 |
| `ptr_is_null(p)` | 浠绘剰鎸囬拡锛沚ool | 涓庣┖鎸囬拡姣旇緝 |
| `ptr_to_int(p)` | 浠绘剰鎸囬拡锛沬nt | 鍦板潃鏁板€硷紱鍙敤浜庢棩蹇?FFI/寰€杩?|
| `ptr_from_int(n)` | 缁撴灉绫诲瀷鏉ヨ嚜涓婁笅鏂囷紙缁戝畾娉ㄨВ/鍙傛暟/杩斿洖绫诲瀷锛夛紱unsafe | `inttoptr` 閲嶅缓锛沗ptr_from_int(0)` 涓虹┖鎸囬拡锛涗吉閫犲湴鍧€鏄?UB 鍚堝悓 |
| `ptr_size_of(p)` | 浠绘剰鏀寔鐨?pointee锛沬nt | `sizeof(T)`锛堢紪璇戞湡甯搁噺锛孡LVM 甯冨眬锛?|
| `ptr_align_of(p)` | 浠绘剰鏀寔鐨?pointee锛沬nt | `alignof(T)`锛堢湡瀹?ABI 瀵归綈锛岀紪璇戞湡甯搁噺锛?|
| `ptr_is_aligned(p)` | 浠绘剰鎸囬拡锛沚ool | 鍦板潃鎸?pointee 鑷劧瀵归綈锛涚┖鎸囬拡瀵逛换浣曞榻愰兘涓?true锛沘lign=1 鎭?true |
| `ptr_addr_of(x)` | place锛氬彉閲忋€乻truct 瀛楁锛堝祵濂楋級銆佹暟缁勫厓绱狅紱杩斿洖 `*const T` | 璇?place 鐨勫湴鍧€锛涜姹?place 鏈夌ǔ瀹氬瓨鍌紱涓存椂鍊?鍑芥暟璋冪敤缁撴灉琚嫆缁濓紱鈥滃彧璇烩€濅笉瑕佹眰 `mut` |
| `ptr_addr_of_mut(x)` | 鍚屼笂锛屼絾鏍圭粦瀹氬繀椤诲０鏄庝负 `mut`锛坄mut` 鍙傛暟甯﹀悓涓€ bit锛涘瓧娈?鍏冪礌閫掑綊鍒版牴锛?| 鍙啓 place 鍦板潃锛涢潪 `mut` 缁戝畾妫€鏌ュ櫒鎷掔粷锛涙暟缁勫悕鍦板潃鏄厓绱犵紦鍐插湴鍧€锛坄*mut Array[T,N]`锛?|
| `ptr_cast(p)` | 缁撴灉绫诲瀷鏉ヨ嚜涓婁笅鏂囷紱婧?鐩爣鍧囨寚閽堬紱pointee 浠绘剰鏀寔绫诲瀷锛沗*const鈫?mut` 鎷掔粷 | 绾綅閲嶈В閲婏紙涓嶅啀妫€鏌ュ榻?澶у皬锛夛紱绫诲瀷闂磋浆鎹㈢殑鏄惧紡 unsafe 鍏ュ彛 |
| `ptr_null()` | 缁撴灉绫诲瀷鏉ヨ嚜涓婁笅鏂囷紱鍙?`*const T` 鎴?`*mut T` | 绌烘寚閽?|
| `alloc_value(x)` | `x: T`锛涜繑鍥?`*mut T` | `malloc(sizeof(T))`锛屾妸 `x` 鎸夊€煎瓨鍏ワ紙struct/enum/str 澶嶅埗锛涙暟缁勫厓绱犲唴鑱斿鍒讹紱闆跺瓧鑺備笉 store锛夛紱鍒嗛厤澶辫触杩斿洖 null锛涗笉鍒濆鍖栧叾浣欏瓧鑺?|
| `alloc_array(xs)` | `xs: Array[T,N]`锛涜繑鍥?`*mut T`锛堟寚鍚戦鍏冪礌锛?| `malloc(N*sizeof(T))` 骞跺鍒?`xs` 鐨勫叏閮ㄥ厓绱狅紱绌烘暟缁?闆跺瓧鑺傝繑鍥?malloc(0) 缁撴灉锛涘け璐?null |
| `ptr_realloc(p, n)` | `p: *mut T`锛宍n: int`锛涜繑鍥?`*mut T` | 浠?*鍏冪礌涓暟**閲嶅垎閰嶏紱`realloc` 淇濈暀鏃у唴瀹癸紙鏃у潡鍒版柊澶у皬锛夆€斺€斿闀?缂╁皬閮戒繚鐣欏墠缂€锛涘け璐ヨ繑鍥?null 涓旀棫鍧椾粛鏈夋晥锛堣皟鐢ㄨ€呬繚鐣欐棫鎸囬拡锛夛紱`n==0` 閲婃斁 `p` 骞惰繑鍥?null锛沗n<0` 涓?`n*sizeof(T)` 婧㈠嚭鍦ㄨ皟鐢ㄥ panic |
| `ptr_free(p)` | `p: *mut T`锛坄*const` 鎷掔粷锛夛紱杩斿洖 None | 閲婃斁锛沗p` 涓?null 瀹夊叏锛涗笌 `mem.release(ptr_to_int(p))` 鍚屼竴鍒嗛厤鍣紝鏃犲ご閮?鍋忕Щ锛堜袱鑰呭彲浜掓崲锛沗mem.release` 鏄棫 int API锛?|
| `ptr_memcpy(d, s, n)` | `d: *mut T`锛宍s: *const T`/`*mut T` 鍚?pointee锛沗n: int` | 澶嶅埗 `n` 涓厓绱狅紙`n*sizeof(T)` 瀛楄妭锛夛紱`n<0`/婧㈠嚭 panic锛沗n==0` 涓嶈皟鐢紱瑕佹眰婧?鐩殑涓嶉噸鍙狅紝閲嶅彔鏄?unsafe 鍚堝悓 |
| `ptr_memmove(d, s, n)` | 鍚屼笂 | 鍚屼笂锛屼絾**鍏佽閲嶅彔**锛坔ost `memmove`锛涙祴璇曚簡鍙崇Щ閲嶅彔锛?|

`ptr_offset` 瓒婄晫/璐熷亸绉?璺ㄥ垎閰嶃€乣ptr_load/store` 绌烘寚閽?瓒婄晫/鏈榻?鎮瀭銆?`ptr_addr_of` 杩斿洖鍦板潃鍦ㄥ彉閲忕寮€浣滅敤鍩熷悗鐨勪娇鐢ㄣ€侀噴鏀惧悗浣跨敤銆侀噸澶嶉噴鏀俱€?`ptr_realloc` 鍚庣户缁娇鐢ㄦ棫鎸囬拡銆乣ptr_cast` 鍚庣殑瀵归綈/鏈夋晥鎬с€乣ptr_memcpy` 閲嶅彔銆?`ptr_from_int` 闈炵湡瀹炲湴鍧€锛岄兘鏄?**unsafe 鍚堝悓**锛歯ative 鍙兘宕╂簝鎴栬鍒板瀮鍦撅紝涓嶆槸
绫诲瀷绯荤粺鎵胯銆傛湰鍒囩墖娌℃湁杩愯鏈熻竟鐣?provenance 杩借釜锛埪?.2锛夈€傛祴璇曞彧杩愯鍚堝悓鍐?绋嬪簭銆傚鐓ф祴璇曡 搂8銆?
杩愮畻绗︼細`*p`銆乣p + 1`銆乣p == q` 绛夊啓妫€鏌ュ櫒鎷掔粷锛堟寚鍚?`ptr_load`/`ptr_offset`/
`ptr_eq`锛夛紱`ptr_eq` 鍏佽鍚屼竴 pointee 鐨?`*mut`/`*const` 姣旇緝銆?
## 5. 鍒嗛厤銆佺┖鎸囬拡涓?FFI typed ABI

`library/std/src/mem/mod.vel` 浠嶆湁鏃ф爣閲忓寘瑁?`alloc_int/u8/i32/float` 涓?`null_int/u8/i32/float`锛堝唴閮ㄧ粡瀹夊叏 `std.sys`/`std.sys.windows` 鐨?`unsafe extern c` 澹版槑锛孡LVM 闄嶄负姣忔ā鍧楃敓鎴愮殑 `vl$ptr_alloc_*`/`vl$ptr_null`
helper锛孶CRT `malloc` 鍏ュ彛锛夛紱**娌℃湁鏀瑰姩 `library/std/**`**銆傛柊绫诲瀷鐨?typed
鍒嗛厤/绌烘寚閽堜笉璧?stdlib锛岃€岀敱璇█鍘熻 `alloc_value`/`alloc_array`/`ptr_null`
鎻愪緵锛坄let p: *mut S = ptr_null()`銆乣alloc_value(S(...))` 绛夛級銆俙std.mem` 鐨?`alloc_*` 鎸囬拡鍙敤 `ptr_free` 閲婃斁锛堝悓涓€鍒嗛厤鍣紝鏃犲ご閮級锛屼篃鍙户缁?`mem.release(ptr_to_int(p))`銆?
FFI typed ABI 涓嶅彉锛歚unsafe extern c def` 鐨勫弬鏁?杩斿洖鍙互鏄?`*mut T`/`*const T`
锛堝惈 pointee 绫诲瀷锛夛紱LLVM 鐢熸垚鐪熸鐨?`ptr` 绛惧悕锛埪? 鐨?`ptr_basic` 涓?`vela_ptr_sum_i64(p: *mut int, n: int)` 浠嶆祴璇曪級銆侰/LLVM 涓嶈璇嗙殑 pointee
锛坰truct/array/str锛夎法 `extern c` 鏄惁鍙浠嶆部鐢ㄦ棦鏈夊悗绔檺鍒讹紝涓嶅湪鏈垏鐗囨墿澶с€?
## 6. 鎵ц璺緞

- **LLVM锛坣ative锛?*锛氭柊鏂囦欢 `compiler/pkgs/llvm_backend/src/lower_ptr.vel`
  锛坄ll_ptr_load_value`/`ll_ptr_store_pk`/`ll_ptr_offset_by`/
  `ll_ptr_elem_size`/`ll_ptr_elem_align`/`ll_ptr_realloc_to`/
  `ll_ptr_memcopy_elem`/`ll_alloc_value_of`/`ll_alloc_array_of` 绛夛級锛涙€?  dispatch 鍦?`lower_expr.vel` 鐨?`is_ptr_builtin(b)` 鍒嗘敮锛宍ptr_addr_of` 鐨?  place 鍒ゅ畾涔熷湪璇ユ枃浠剁殑 `ll_ptr_addr_of`锛堝鐢?`ll_field_addr`/
  `ll_index_addr`/`ll_addr`锛屾暟缁勫厓绱犲甫瓒婄晫妫€鏌ワ級銆俙ptr_load` 鐨勮仛鍚堢粨鏋滃啓鍒?  璋冪敤鑺傜偣棰勭暀鐨?entry-block 妲斤紱鏁扮粍鍊煎嵆鍏冪礌鍦板潃銆俙ptr_offset` 鐢?  `gep i8` + 缂栬瘧鏈?stride锛圠LVM 甯冨眬锛夛紱`ptr_memcpy/memmove` 璋?UCRT
  `memcpy`/`memmove`锛沗ptr_realloc` 璋?UCRT `realloc` 骞跺仛璐熸暟/婧㈠嚭/闆惰鏁?  妫€鏌ワ紙闆惰鏁板厛 `free` 鍐嶈繑鍥?null锛夛紱绐勫寲閫氳繃 `ll_fit`锛堝悓缁戝畾绐勫寲妫€鏌ワ級銆?  `ll_type_of_st` 鐜板湪鏀寔鎸囬拡/鍑芥暟鍊煎瓧娈碉紱`ll_param_type` 鏀寔鎸囬拡/鍑芥暟
  鍙傛暟锛沗expr_packed` 瀵?struct 鏁扮粍鍚嶉噸寤?canonical elem row锛堜慨澶?checker
  mut bit 姹℃煋 `unpack_elem_sid`锛夈€?- **瑙ｉ噴鍣?*锛氭槑纭?**native-only**锛歚interp_values.do_builtin` 鐢?  `is_ptr_builtin(b)` 瑕嗙洊鍏ㄩ儴 20 涓師璇紝缁熶竴 trap 鈥渞aw-pointer operations are
  native-only ...鈥濄€傝В閲婂櫒娌℃湁鍙毚闇茬殑瀹夸富鍦板潃绌洪棿銆佷篃娌℃湁涓?LLVM 甯冨眬涓€鑷寸殑
  澶嶅悎绫诲瀷瀛楄妭瑙嗗浘锛屽洜姝や笉瀹炵幇锛涘叡浜鏌ュ櫒鐨勭被鍨?unsafe 瑙勫垯涓よ竟涓€鑷达紝鍙湁
  native 鑳借繍琛屼娇鐢ㄦ寚閽堝師璇殑绋嬪簭锛坄tests/cases/core/ptr_interp_boundary.vel`
  浠?`refuse-interp` 璁板綍杩欎竴杈圭晫锛夈€傛病鏈夊湪 native 涓庤В閲婂櫒涔嬮棿鍒堕€犻潤榛樹笉鍚?  璇箟銆?- 娴嬭瘯妯″紡锛歚ptr_basic/ptr_struct/ptr_scalars/ptr_ops` 涓?manifest 鐨?`native`
  鐢ㄤ緥锛沗ptr_narrow_overflow` 涓?`panic`锛堢紪璇戣繍琛?panic锛岃В閲婂櫒鎷掔粷锛夛紱
  `ptr_interp_boundary` 涓?`refuse-interp`锛沜heck 鎷掔粷鐢ㄤ緥涓?`refuse`銆?
## 7. 鏄庣‘鐨勭己鍙ｏ紙涓嶈兘澹扮О瀹屾暣妯″瀷锛?
1. **瀹夊叏鍊熺敤寮曠敤 `&T`/`&mut T` 灏氭湭瀹炵幇**锛氭病鏈夊€熺敤璇硶銆佺敓鍛藉懆鏈熸爣娉?鎺ㄦ柇銆?   NLL銆佺嫭鍗犲埆鍚嶅垎鏋愩€佺姝㈡偓鍨傚紩鐢ㄧ殑绫诲瀷瑙勫垯锛涚幇鏈夋墍鏈夋潈浠嶆槸鍙傛暟鎸夊€?鏁扮粍 Move/
   鍗曟璋冪敤鍊熺敤鎺╃爜锛坄docs/OWNERSHIP.zh-CN.md`锛夛紝涓嶈兘鏇夸唬鍊熺敤妫€鏌ュ櫒銆?2. **娌℃湁甯﹁繍琛屾椂 provenance/杈圭晫/鏈夋晥鎬ф鏌ョ殑鎸囬拡**锛氭病鏈夊垎閰嶈〃銆佽竟鐣屾鏌ャ€?   tagged pointer銆乸rovenance 浼犳挱鎴?Miri 寮忓姩鎬佹娴嬶紱瓒婄晫/鎮瀭/鍙岄噸閲婃斁/绌?   瑙ｅ紩鐢?鏈榻?鏈垵濮嬪寲璇讳粛鏄?UB 鍚堝悓銆俙ptr_offset` 涓嶅仛杈圭晫鎴栦箻娉曟孩鍑烘鏌ワ紱
   `ptr_memcpy` 閲嶅彔鏄?UB锛堜粎 `ptr_memmove` 淇濊瘉閲嶅彔姝ｇ‘锛夈€?3. **pointee 鑼冨洿**锛氬祵濂楁暟缁勭被鍨?`Array[Array[T,N],M]` 涓嶆槸 Vela 鐜版湁绫诲瀷绯荤粺
   鐨勪竴閮ㄥ垎锛坄elem_kind_of` 瀵规暟缁勫厓绱犺繑鍥?K_BAD锛夛紝鍥犳娌℃湁 `*mut Array[Array[
   ...]]`锛沗str`/bytes 鐨勫垏鐗囪鍥俱€乣bytes` 绫诲瀷鏁翠綋浠嶇己澶憋紙`*mut str` 鍙槸 16
   瀛楄妭 {ptr,len} 鍊肩殑璇诲啓锛屼笉寤堕暱鍏跺瓧鑺傜敓鍛芥湡锛夛紱enum 瀛楁/鏁扮粍鐨勫悗绔檷绾т粛
   娌跨敤鏃㈡湁鏀寔搴︼紙struct 鎸囬拡璺緞宸叉祴璇曪紝enum pointee 鍘熻璺緞瀹炵幇浣嗘祴璇曡鐩?   鏈夐檺锛夛紱鍑芥暟 pointee 瀛樼殑鏄?Vela closure 璁板綍鎸囬拡锛屼笉鏄?C 鍑芥暟鎸囬拡 ABI銆?4. **unsafe 杈圭晫缁嗚妭**锛歚unsafe def` 鏂规硶浠嶈 parser 鎷掔粷锛沴ambda 闇€瑕佽嚜宸辩殑
   `unsafe { ... }` 鍧楋紱妯″潡绾?capability 澹版槑缂哄け锛泆nsafe 鍐呯殑瓒婄晫/瀵归綈浠嶆槸
   浣滆€呰矗浠汇€?5. **缂哄皯鐨?API**锛歚ptr::swap/swap_nonoverlapping/swap_bytes`銆乣offset_from`銆?   wrapping 绠楁湳銆乣read_unaligned/write_unaligned`銆乣volatile` 璇?鍐欍€乣NonNull`銆?   `dangling`銆佹寜瀵归綈鍊肩殑 allocator/Layout API銆乣transmute`銆乣Box/Vec/String::
   from_raw` 鏃忥紱`ptr_realloc` 鍙帴鍙楀厓绱犺鏁帮紙鏃犲瓧鑺傛暟鐗堟湰锛夛紱`alloc_value`/
   `alloc_array` 涓嶅垵濮嬪寲 padding/鍏朵綑瀛楄妭銆佷笉杩斿洖閿欒鐮侊紙null 琛ㄧず澶辫触锛夈€?6. **娉涘瀷浜や簰鐨勫墿浣?*锛氭湰鍒囩墖鏀寔鎸囬拡浣滀负娉涘瀷鍑芥暟鍙傛暟/杩斿洖鍜屾硾鍨?struct 瀛楁锛?   浣?`*const T` 涓嶅惈鐢熷懡鍛ㄦ湡锛屾硾鍨?trait 瀵硅薄/`unsafe impl` 涓嶅瓨鍦紱generic
   鏂规硶浠嶇己澶便€?7. **`addr_of` 鐨勮寖鍥?*锛氬彧鎺ュ彈鍙橀噺/鍙傛暟銆乻truct 瀛楁锛堝祵濂楋級銆佹暟缁勫厓绱狅紙宓屽锛夛紱
   涓存椂鍊笺€佸嚱鏁拌皟鐢ㄧ粨鏋溿€乣ptr_load` 缁撴灉涓嶈鎺ュ彈锛堟棤绋冲畾鍦板潃/鏃?place 璇箟锛夈€?   涓嶆敮鎸佸彇 `ptr_addr_of(ptr_load(p).f)` 杩欑被闂存帴 place锛涜繖鏄竴涓槑纭殑鎷掔粷锛?   涓嶆槸闈欓粯閿欒銆?8. **`std.mem` 鏃ф暣鏁?API 浠嶆槸瀹夊叏杈圭晫缂哄彛**锛歚block/load_i64/store_i64/
   release/copy/fill` 鏄畨鍏?`pub def`锛屼换浣?`int` 閮借兘杩涘叆锛屽畨鍏ㄤ唬鐮佸彲鐢?   `ptr_to_int(p)` + `load_i64` 缁曡繃 typed pointer 鐨?unsafe 闂ㄧ锛涙湰浠诲姟娌℃湁
   鏀?`library/std/**`锛岃娓呯悊锛圙-31锛夌暀缁欏悗缁?stdlib/瀹夊叏杈圭晫浠诲姟锛屾槑纭褰曚负
   鍓╀綑缂哄彛锛屼笉绛変环浜庡凡瀹夊叏銆?9. **骞跺彂/FFI 浜や簰**锛氭病鏈?`Send`/`Sync`/auto trait銆佸師瀛愮被鍨?鍐呭瓨搴?fence锛?   raw pointer 鍙瀹夊叏浠ｇ爜璺ㄧ嚎绋嬬粡 `int` 浼犻€掞紙`std.thread` 鏃?API锛夛紝鏁版嵁绔炰簤
   浠嶆槸 UB锛沗unsafe extern c` 鍥炶皟銆佽法 FFI 鐢熷懡鍛ㄦ湡/鎵€鏈夋潈杞Щ銆乸anic 璺?FFI
   瑙勫垯鍧囨湭瀹炵幇锛沘rray/str/bytes 璺?FFI 鐨勫竷灞€绾﹀畾鏈墿澶с€?
## 8. 娴嬭瘯锛堝綋鍓嶆爲锛?
- 姝ｅ悜 native锛歚tests/cases/core/ptr_basic.vel`锛堝師鏈夛細鏍囬噺 alloc/load/store/
  offset/eq/size/align/addr_of/FFI typed 鍙傛暟锛夛紝
  `ptr_struct.vel`锛坰truct pointee load/store銆佸祵濂楀瓧娈靛湴鍧€涓庡啓鍥炪€佹暟缁勫厓绱?  鍦板潃銆乻truct 鏁扮粍 stride/size/align銆乣*mut Array[int,4]`/`*mut Array[Outer,2]`
  鐨?alloc_value/ptr_cast/ptr_store/ptr_load銆乸tr_free锛夛紝
  `ptr_scalars.vel`锛坆ool銆乫32銆乻tr pointee锛屽祵濂楁寚閽?`*mut *mut int`銆佸嚱鏁板€?  pointee 鍙婅皟鐢ㄣ€佹硾鍨?`idp[*mut int]`/`read_via[int]`/`Holder[*mut int]`锛夛紝
  `ptr_ops.vel`锛坅lloc_array銆乺ealloc 澧為暱/缂╁皬/0銆乵emmove 閲嶅彔銆乵emcpy銆?  ptr_size_of/align_of銆乸tr_is_aligned 鍚湭瀵归綈鍦板潃銆乸tr_cast/ptr_from_int/
  ptr_null銆佺獎鍖栬寖鍥村唴鐨?i32/u8 store銆乴egacy alloc + ptr_free锛夈€?- 杩愯鏈?panic锛歚ptr_narrow_overflow.vel`锛坄ptr_store(u8, 300)` 杩愯鏈熸嫆缁濓紝
  瑙ｉ噴鍣ㄦ寜 native-only 杈圭晫鎷掔粷锛夈€?- 瑙ｉ噴鍣ㄨ竟鐣岋細`ptr_interp_boundary.vel`锛坄refuse-interp`锛夈€?- 鎷掔粷锛坄tests/cases/core/check_cases/`锛夛細鏃㈡湁 `ptr_safe_refuse`銆?  `ptr_mut_refuse`銆乣ptr_value_refuse`銆乣ptr_arith_refuse`銆?  `ptr_compare_refuse`锛涙柊澧?`ptr_const_to_mut_refuse`銆?  `ptr_arg_const_to_mut_refuse`銆乣ptr_addr_mut_nonmut_refuse`銆?  `ptr_addr_temp_refuse`銆乣ptr_cast_const_mut_refuse`銆?  `ptr_cast_no_type_refuse`銆乣ptr_from_int_safe_refuse`銆?  `ptr_store_struct_refuse`銆乣ptr_free_const_refuse`銆?  `ptr_memcpy_type_refuse`銆乣ptr_addr_mut_field_nonmut_refuse`銆?  `ptr_addr_safe_refuse`銆?- 璁板綍锛歚tests/golden/ptr_*.out|err` 涓?`tests/golden/digests.txt` 宸茬敤褰撳墠
  缂栬瘧鍣ㄩ噸褰曪紱`tests/manifest.txt` 宸茬櫥璁颁笂杩?17 涓柊鐢ㄤ緥銆?
瀹炵幇浣嶇疆锛歚compiler/pkgs/sema/src/check_ptr.vel`锛堟柊锛屾寚閽堟鏌ヨ鍒欙級銆?`check_helpers.vel`锛坱ype spelling/pointee 瑙勫垯/place 妫€鏌?鎸囬拡璧嬪€硷級銆?`check_own.vel`锛堟寚閽堢粨鏋?packed kind锛夈€乣check_async.vel`锛坄ck_ty_text`/
aw_expr锛夈€乣checker.vel`锛堝鎵樹笌缁戝畾/瀛楁/杩斿洖妫€鏌ワ級銆乣generics.vel`锛堟寚閽?subst/key锛夈€乣resolver.vel`锛堟柊 builtin id 涓?arity锛夈€?`compiler/pkgs/core/src/state.vel`锛圥ointee 鎻忚堪绗﹁〃涓?packed 缂栫爜銆佹柊 B_*锛夈€?`core/type_info.vel`锛坱ype_packed/expr_packed/array_elem_pk锛夈€?`compiler/pkgs/llvm_backend/src/lower_ptr.vel`锛堟柊锛屾墍鏈夋寚閽?lowering helper锛夈€?`lower_expr.vel`锛坉ispatch 涓?`ll_ptr_addr_of`锛夈€乣rt_async.vel`/
`rt_io_os.vel`锛堝弬鏁?瀛楁 IR 绫诲瀷锛夈€?`compiler/pkgs/llvm_shim/src/llvm_c.vel`+`llvm_shim.vel`锛圠LVM ABI 瀵归綈/瀛楁
鍋忕Щ缁戝畾锛夈€乣compiler/pkgs/interp/src/interp_values.vel`锛坣ative-only 闂ㄧ锛夈€?`compiler/pkgs/llvm_shim/src/llvm_shim.vel` 涓€澶?`ptr_addr_of_mut(idx)` 缁戝畾
杩佺Щ涓?`mut idx`锛堟柊 mut 妫€鏌ョ殑蹇呴渶杩佺Щ锛屼粎缂栬瘧鍣ㄥ疄鐜颁唬鐮侊級銆?
## 9. 楠岃瘉璁板綍

- `tools\build.ps1 -Dev -Quiet` 澶氳疆杩唬閫氳繃锛坰eed 閲嶅缓 stage1锛夈€?- 鏈€缁堟甯告瀯寤?`tools\build.ps1 -Quiet`锛?*RESULT: ok**锛坰elf-compile銆乪mit
  bootstrap IR銆乪mit stage2 IR銆丩LVM IR fixpoint **52,008,016 bytes identical**銆?  package build compiler銆乸ackage-build smoke锛夈€?- seed锛歠ixpoint 鍚庢妸宸查獙璇?stage2 `build\vela.exe` 鐢?`tools/seed.ps1 pack`
  閲嶆墦涓?`compiler/bootstrap/vela-seed.exe.gz`锛?*2,592,803 瀛楄妭**锛夛紱inflate
  鍥炴潵鐨?exe SHA-256 涓?stage2 鐩稿悓锛屽啀 pack 鐨?gzip SHA-256 涓庡叆搴?seed 鐩稿悓
  锛堝線杩旀牳瀵归€氳繃锛夈€傛湭鐢?`-RegenerateSeed` 璺緞銆?- 鍏ㄩ噺娴嬭瘯锛歚tests/run_tests.exe digests` 鏇存柊 62 鏉?digest锛涢殢鍚?  `tests/run_tests.exe all`锛堝惈 `selfhost_fixpoint`锛夛細
  **479 passed, 0 failed锛?79 checks锛?92 captures锛?*銆?- `tools/check-repository.ps1`锛?*RESULT: ok**锛?057 tracked files锛屾ā鍧楄鏁版杞?  鏈秴锛歭ower_expr 2242/2300銆乬enerics 2072/2200銆乺esolver 1974/2100锛屽叾浣欌墹2000锛?  鏂版ā鍧?check_ptr 330 琛屻€乴ower_ptr 430 琛岋級銆?- 鍘嗗彶璁板綍锛堟鍓嶇殑鍚堝苟/瀹归噺涓婅皟锛変繚鐣欏湪 git 鍘嗗彶涓紱鏈枃鍙弿杩板綋鍓嶅垎鏀幇鐘躲€?
**浠诲姟鎸囧悜**锛氬畬鏁村唴瀛樺畨鍏ㄦā鍨嬶紙瀹夊叏寮曠敤/鍊熺敤/鐢熷懡鍛ㄦ湡銆丏rop銆乸rovenance/
杈圭晫/UB 妫€娴嬨€佸畨鍏?`std.mem`銆佸垏鐗囥€乤tomics/Send/Sync 绛夛級浠嶇敱鍚庣画 task-25/
task-38/task-39/task-40 绛夋壙鎷咃紱鏈垏鐗囧畬鎴愮殑鏄?typed raw pointer 璇█鍘熻涓?native lowering 鐨勭郴缁熷寲琛ュ叏锛屼笉鑳芥嵁姝ゅ０绉板唴瀛樺畨鍏ㄥ凡瑙ｅ喅銆?
