// Made by src/gpu/make_ptx.sh from selftest_kernels.c, checksum 00f962c66d40dfca
R"PTX(.version 4.2
.target sm_50
.address_size 64
.visible .entry gpu_gemm(
	.param .align 8 .b8 gpu_gemm_param_0[80],
	.param .u32 gpu_gemm_param_1
)
{
	.reg .pred 	%p<60>;
	.reg .b32 	%r<124>;
	.reg .f32 	%f<228>;
	.reg .b64 	%rd<141>;
	.shared .align 4 .b8 gpu_gemm_body_$_sa[4096];
	.shared .align 4 .b8 gpu_gemm_body_$_sx[8192];
	ld.param.u32 	%r58, [gpu_gemm_param_1];
	mov.u32 	%r59, %ctaid.x;
	add.s32 	%r60, %r59, %r58;
	ld.param.u64 	%rd61, [gpu_gemm_param_0+24];
	cvta.to.global.u64 	%rd4, %rd61;
	ld.param.v2.u32 	{%r1, %r2}, [gpu_gemm_param_0+32];
	ld.param.v2.u32 	{%r3, %r61}, [gpu_gemm_param_0+40];
	ld.param.v2.u32 	{%r6, %r7}, [gpu_gemm_param_0+56];
	ld.param.v2.u32 	{%r8, %r9}, [gpu_gemm_param_0+64];
	add.s32 	%r62, %r1, 31;
	shr.s32 	%r63, %r62, 31;
	shr.u32 	%r64, %r63, 27;
	add.s32 	%r65, %r62, %r64;
	shr.s32 	%r66, %r65, 5;
	div.s32 	%r68, %r60, %r66;
	mul.lo.s32 	%r69, %r68, %r66;
	sub.s32 	%r70, %r60, %r69;
	mul.lo.s32 	%r11, %r61, %r3;
	shl.b32 	%r12, %r70, 5;
	shl.b32 	%r13, %r68, 6;
	bar.sync 	0;
	setp.gt.s32 	%p1, %r2, 0;
	mov.u32 	%r14, %tid.x;
	shl.b32 	%r108, %r14, 2;
	shr.u32 	%r109, %r14, 1;
	setp.eq.s32 	%p59, %r3, 1;
	mov.u64 	%rd129, 0;
	@%p1 bra 	$L__BB0_4;
	bra.uni 	$L__BB0_1;
$L__BB0_4:
	ld.param.u64 	%rd58, [gpu_gemm_param_0];
	cvta.to.global.u64 	%rd1, %rd58;
	ld.param.u64 	%rd59, [gpu_gemm_param_0+8];
	cvta.to.global.u64 	%rd2, %rd59;
	ld.param.v2.u32 	{%r4, %r5}, [gpu_gemm_param_0+48];
	cvt.s64.s32 	%rd5, %r4;
	and.b32  	%r74, %r14, 63;
	or.b32  	%r17, %r13, %r74;
	cvt.s64.s32 	%rd6, %r7;
	cvt.s64.s32 	%rd7, %r5;
	shr.u32 	%r18, %r14, 6;
	and.b32  	%r111, %r108, 28;
	and.b32  	%r110, %r109, 508;
	and.b32  	%r77, %r14, 31;
	or.b32  	%r21, %r77, %r12;
	mul.wide.s32 	%rd62, %r21, %r4;
	shl.b64 	%rd63, %rd62, 2;
	add.s64 	%rd8, %rd1, %rd63;
	mul.wide.s32 	%rd64, %r21, 4;
	add.s64 	%rd9, %rd1, %rd64;
	shr.u32 	%r112, %r14, 5;
	shr.u32 	%r78, %r14, 4;
	mov.u64 	%rd65, gpu_gemm_body_$_sa;
	mul.wide.u32 	%rd66, %r14, 4;
	add.s64 	%rd10, %rd65, %rd66;
	cvt.u64.u32 	%rd67, %r78;
	and.b64  	%rd11, %rd67, 60;
	mov.u64 	%rd68, gpu_gemm_body_$_sx;
	add.s64 	%rd12, %rd68, %rd66;
	and.b32  	%r79, %r14, 7;
	mul.wide.u32 	%rd69, %r79, 16;
	add.s64 	%rd70, %rd69, %rd65;
	add.s64 	%rd13, %rd70, 8;
	mul.wide.u32 	%rd71, %r14, 2;
	and.b64  	%rd72, %rd71, 2032;
	add.s64 	%rd73, %rd72, %rd68;
	add.s64 	%rd14, %rd73, 8;
	mov.b32 	%r114, 0;
	mov.f32 	%f196, 0f00000000;
	setp.ge.s32 	%p3, %r21, %r1;
	setp.eq.s32 	%p4, %r9, 0;
	setp.lt.s32 	%p6, %r17, %r11;
	mov.f32 	%f197, %f196;
	mov.f32 	%f198, %f196;
	mov.f32 	%f199, %f196;
	mov.f32 	%f200, %f196;
	mov.f32 	%f201, %f196;
	mov.f32 	%f202, %f196;
	mov.f32 	%f203, %f196;
	mov.f32 	%f204, %f196;
	mov.f32 	%f205, %f196;
	mov.f32 	%f206, %f196;
	mov.f32 	%f207, %f196;
	mov.f32 	%f208, %f196;
	mov.f32 	%f209, %f196;
	mov.f32 	%f210, %f196;
	mov.f32 	%f211, %f196;
	mov.u32 	%r113, %r2;
	bra.uni 	$L__BB0_5;
$L__BB0_21:
	bar.sync 	0;
	add.s32 	%r114, %r114, 32;
	add.s32 	%r113, %r113, -32;
	add.s32 	%r112, %r112, 32;
	setp.lt.s32 	%p14, %r114, %r2;
	@%p14 bra 	$L__BB0_5;
	bra.uni 	$L__BB0_2;
$L__BB0_5:
	sub.s32 	%r31, %r2, %r114;
	min.s32 	%r32, %r31, 32;
	shl.b32 	%r33, %r32, 5;
	setp.ge.s32 	%p2, %r14, %r33;
	mov.u64 	%rd130, %rd10;
	mov.u32 	%r115, %r112;
	mov.u32 	%r116, %r14;
	@%p2 bra 	$L__BB0_6;
	bra.uni 	$L__BB0_17;
$L__BB0_6:
	mov.u64 	%rd132, %rd129;
	@%p6 bra 	$L__BB0_7;
	bra.uni 	$L__BB0_12;
$L__BB0_7:
	mov.u32 	%r117, %r17;
	@%p59 bra 	$L__BB0_9;
	div.s32 	%r117, %r17, %r3;
$L__BB0_9:
	mov.u64 	%rd82, 0;
	cvta.to.global.u64 	%rd83, %rd82;
	setp.eq.s64 	%p8, %rd4, %rd83;
	cvt.s64.s32 	%rd19, %r117;
	mov.u64 	%rd131, %rd19;
	@%p8 bra 	$L__BB0_11;
	mul.wide.s32 	%rd84, %r117, 4;
	add.s64 	%rd20, %rd4, %rd84;
	ld.global.s32 	%rd131, [%rd20];
$L__BB0_11:
	cvt.u32.u64 	%r81, %rd19;
	mul.lo.s32 	%r82, %r81, %r3;
	sub.s32 	%r83, %r17, %r82;
	mul.lo.s64 	%rd85, %rd131, %rd6;
	cvt.s64.s32 	%rd86, %r83;
	add.s64 	%rd87, %rd85, %rd86;
	mul.lo.s64 	%rd88, %rd87, %rd7;
	shl.b64 	%rd89, %rd88, 2;
	add.s64 	%rd90, %rd2, %rd89;
	mul.wide.u32 	%rd91, %r114, 4;
	add.s64 	%rd92, %rd90, %rd91;
	cvta.global.u64 	%rd132, %rd92;
$L__BB0_12:
	setp.ge.s32 	%p9, %r18, %r32;
	@%p9 bra 	$L__BB0_20;
	add.s64 	%rd134, %rd132, %rd11;
	mov.u64 	%rd133, %rd12;
	mov.u32 	%r118, %r18;
	bra.uni 	$L__BB0_14;
$L__BB0_19:
	st.shared.f32 	[%rd130], %f194;
	add.s32 	%r116, %r116, 128;
	add.s32 	%r115, %r115, 4;
	add.s64 	%rd130, %rd130, 512;
	setp.lt.s32 	%p5, %r116, %r33;
	@%p5 bra 	$L__BB0_17;
	bra.uni 	$L__BB0_6;
$L__BB0_17:
	mov.f32 	%f194, 0f00000000;
	@%p3 bra 	$L__BB0_19;
	cvt.u64.u32 	%rd74, %r115;
	mul.lo.s64 	%rd75, %rd74, %rd5;
	shl.b64 	%rd76, %rd75, 2;
	add.s64 	%rd77, %rd9, %rd76;
	mul.wide.u32 	%rd78, %r115, 4;
	add.s64 	%rd79, %rd8, %rd78;
	selp.b64 	%rd80, %rd77, %rd79, %p4;
	ld.global.f32 	%f194, [%rd80];
	bra.uni 	$L__BB0_19;
$L__BB0_16:
	st.shared.f32 	[%rd133], %f195;
	add.s32 	%r118, %r118, 2;
	add.s64 	%rd134, %rd134, 8;
	add.s64 	%rd133, %rd133, 512;
	setp.lt.s32 	%p11, %r118, %r32;
	@%p11 bra 	$L__BB0_14;
	bra.uni 	$L__BB0_20;
$L__BB0_14:
	setp.eq.s64 	%p10, %rd132, 0;
	mov.f32 	%f195, 0f00000000;
	@%p10 bra 	$L__BB0_16;
	ld.f32 	%f195, [%rd134];
	bra.uni 	$L__BB0_16;
$L__BB0_20:
	min.s32 	%r80, %r113, 32;
	max.s32 	%r119, %r80, 1;
	bar.sync 	0;
	setp.lt.s32 	%p12, %r31, 1;
	mov.u64 	%rd135, %rd14;
	mov.u64 	%rd136, %rd13;
	@%p12 bra 	$L__BB0_21;
$L__BB0_22:
	ld.shared.f32 	%f121, [%rd136+-8];
	ld.shared.f32 	%f122, [%rd136+-4];
	ld.shared.f32 	%f123, [%rd136];
	ld.shared.f32 	%f124, [%rd136+4];
	ld.shared.f32 	%f125, [%rd135+-8];
	fma.rn.f32 	%f207, %f125, %f121, %f207;
	fma.rn.f32 	%f206, %f125, %f122, %f206;
	fma.rn.f32 	%f205, %f125, %f123, %f205;
	fma.rn.f32 	%f204, %f125, %f124, %f204;
	ld.shared.f32 	%f126, [%rd135+-4];
	fma.rn.f32 	%f203, %f126, %f121, %f203;
	fma.rn.f32 	%f202, %f126, %f122, %f202;
	fma.rn.f32 	%f201, %f126, %f123, %f201;
	fma.rn.f32 	%f200, %f126, %f124, %f200;
	ld.shared.f32 	%f127, [%rd135];
	fma.rn.f32 	%f199, %f127, %f121, %f199;
	fma.rn.f32 	%f198, %f127, %f122, %f198;
	fma.rn.f32 	%f197, %f127, %f123, %f197;
	fma.rn.f32 	%f196, %f127, %f124, %f196;
	ld.shared.f32 	%f128, [%rd135+4];
	fma.rn.f32 	%f208, %f128, %f121, %f208;
	fma.rn.f32 	%f209, %f128, %f122, %f209;
	fma.rn.f32 	%f210, %f128, %f123, %f210;
	fma.rn.f32 	%f211, %f128, %f124, %f211;
	add.s64 	%rd136, %rd136, 128;
	add.s32 	%r119, %r119, -1;
	add.s64 	%rd135, %rd135, 256;
	setp.eq.s32 	%p13, %r119, 0;
	@%p13 bra 	$L__BB0_21;
	bra.uni 	$L__BB0_22;
$L__BB0_1:
	mov.f32 	%f196, 0f00000000;
	and.b32  	%r111, %r108, 28;
	and.b32  	%r110, %r109, 508;
	mov.f32 	%f197, %f196;
	mov.f32 	%f198, %f196;
	mov.f32 	%f199, %f196;
	mov.f32 	%f200, %f196;
	mov.f32 	%f201, %f196;
	mov.f32 	%f202, %f196;
	mov.f32 	%f203, %f196;
	mov.f32 	%f204, %f196;
	mov.f32 	%f205, %f196;
	mov.f32 	%f206, %f196;
	mov.f32 	%f207, %f196;
	mov.f32 	%f208, %f196;
	mov.f32 	%f209, %f196;
	mov.f32 	%f210, %f196;
	mov.f32 	%f211, %f196;
$L__BB0_2:
	add.s32 	%r26, %r13, %r110;
	setp.lt.s32 	%p15, %r26, %r11;
	@%p15 bra 	$L__BB0_23;
	bra.uni 	$L__BB0_3;
$L__BB0_23:
	mov.u32 	%r120, %r26;
	@%p59 bra 	$L__BB0_25;
	div.s32 	%r120, %r26, %r3;
$L__BB0_25:
	ld.param.u64 	%rd60, [gpu_gemm_param_0+16];
	or.b32  	%r25, %r12, %r111;
	cvta.to.global.u64 	%rd94, %rd129;
	setp.eq.s64 	%p17, %rd4, %rd94;
	cvt.s64.s32 	%rd34, %r120;
	mov.u64 	%rd137, %rd34;
	@%p17 bra 	$L__BB0_27;
	mul.wide.s32 	%rd95, %r120, 4;
	add.s64 	%rd35, %rd4, %rd95;
	ld.global.s32 	%rd137, [%rd35];
$L__BB0_27:
	cvta.to.global.u64 	%rd3, %rd60;
	cvt.s64.s32 	%rd15, %r8;
	cvt.s64.s32 	%rd16, %r6;
	ld.param.u32 	%r10, [gpu_gemm_param_0+72];
	setp.lt.s32 	%p18, %r25, %r1;
	@%p18 bra 	$L__BB0_82;
	bra.uni 	$L__BB0_28;
$L__BB0_82:
	cvt.u32.u64 	%r84, %rd34;
	mul.lo.s32 	%r85, %r84, %r3;
	sub.s32 	%r86, %r26, %r85;
	mul.lo.s64 	%rd96, %rd137, %rd15;
	cvt.s64.s32 	%rd97, %r86;
	add.s64 	%rd98, %rd96, %rd97;
	mul.lo.s64 	%rd99, %rd98, %rd16;
	shl.b64 	%rd100, %rd99, 2;
	add.s64 	%rd38, %rd3, %rd100;
	setp.eq.s32 	%p19, %r10, 0;
	mul.wide.s32 	%rd101, %r25, 4;
	add.s64 	%rd57, %rd38, %rd101;
	mov.f32 	%f224, 0f00000000;
	@%p19 bra 	$L__BB0_84;
	ld.global.f32 	%f224, [%rd57];
$L__BB0_84:
	add.f32 	%f130, %f224, %f207;
	st.global.f32 	[%rd57], %f130;
	or.b32  	%r87, %r25, 1;
	setp.ge.s32 	%p20, %r87, %r1;
	@%p20 bra 	$L__BB0_28;
	mov.f32 	%f225, 0f00000000;
	@%p19 bra 	$L__BB0_87;
	ld.global.f32 	%f225, [%rd57+4];
$L__BB0_87:
	add.f32 	%f132, %f225, %f206;
	st.global.f32 	[%rd57+4], %f132;
	or.b32  	%r88, %r25, 2;
	setp.ge.s32 	%p22, %r88, %r1;
	@%p22 bra 	$L__BB0_28;
	mov.f32 	%f226, 0f00000000;
	@%p19 bra 	$L__BB0_90;
	ld.global.f32 	%f226, [%rd57+8];
$L__BB0_90:
	add.f32 	%f134, %f226, %f205;
	st.global.f32 	[%rd57+8], %f134;
	or.b32  	%r89, %r25, 3;
	setp.ge.s32 	%p24, %r89, %r1;
	@%p24 bra 	$L__BB0_28;
	mov.f32 	%f227, 0f00000000;
	@%p19 bra 	$L__BB0_93;
	ld.global.f32 	%f227, [%rd57+12];
$L__BB0_93:
	add.f32 	%f136, %f227, %f204;
	st.global.f32 	[%rd57+12], %f136;
$L__BB0_28:
	or.b32  	%r49, %r26, 1;
	setp.ge.s32 	%p26, %r49, %r11;
	@%p26 bra 	$L__BB0_3;
	mov.u32 	%r121, %r49;
	@%p59 bra 	$L__BB0_31;
	div.s32 	%r121, %r49, %r3;
$L__BB0_31:
	cvt.s64.s32 	%rd39, %r121;
	mov.u64 	%rd138, %rd39;
	@%p17 bra 	$L__BB0_33;
	mul.wide.s32 	%rd104, %r121, 4;
	add.s64 	%rd40, %rd4, %rd104;
	ld.global.s32 	%rd138, [%rd40];
$L__BB0_33:
	setp.ge.s32 	%p29, %r25, %r1;
	@%p29 bra 	$L__BB0_46;
	cvt.u32.u64 	%r90, %rd39;
	mul.lo.s32 	%r91, %r90, %r3;
	sub.s32 	%r92, %r49, %r91;
	mul.lo.s64 	%rd105, %rd138, %rd15;
	cvt.s64.s32 	%rd106, %r92;
	add.s64 	%rd107, %rd105, %rd106;
	mul.lo.s64 	%rd108, %rd107, %rd16;
	shl.b64 	%rd109, %rd108, 2;
	add.s64 	%rd43, %rd3, %rd109;
	setp.eq.s32 	%p30, %r10, 0;
	mul.wide.s32 	%rd110, %r25, 4;
	add.s64 	%rd44, %rd43, %rd110;
	mov.f32 	%f212, 0f00000000;
	@%p30 bra 	$L__BB0_36;
	ld.global.f32 	%f212, [%rd44];
$L__BB0_36:
	add.f32 	%f138, %f212, %f203;
	st.global.f32 	[%rd44], %f138;
	or.b32  	%r93, %r25, 1;
	setp.ge.s32 	%p31, %r93, %r1;
	@%p31 bra 	$L__BB0_46;
	mov.f32 	%f213, 0f00000000;
	@%p30 bra 	$L__BB0_39;
	ld.global.f32 	%f213, [%rd44+4];
$L__BB0_39:
	add.f32 	%f140, %f213, %f202;
	st.global.f32 	[%rd44+4], %f140;
	or.b32  	%r94, %r25, 2;
	setp.ge.s32 	%p33, %r94, %r1;
	@%p33 bra 	$L__BB0_46;
	mov.f32 	%f214, 0f00000000;
	@%p30 bra 	$L__BB0_42;
	ld.global.f32 	%f214, [%rd44+8];
$L__BB0_42:
	add.f32 	%f142, %f214, %f201;
	st.global.f32 	[%rd44+8], %f142;
	or.b32  	%r95, %r25, 3;
	setp.ge.s32 	%p35, %r95, %r1;
	@%p35 bra 	$L__BB0_46;
	mov.f32 	%f215, 0f00000000;
	@%p30 bra 	$L__BB0_45;
	ld.global.f32 	%f215, [%rd44+12];
$L__BB0_45:
	add.f32 	%f144, %f215, %f200;
	st.global.f32 	[%rd44+12], %f144;
$L__BB0_46:
	or.b32  	%r52, %r26, 2;
	setp.ge.s32 	%p37, %r52, %r11;
	@%p37 bra 	$L__BB0_3;
	mov.u32 	%r122, %r52;
	@%p59 bra 	$L__BB0_49;
	div.s32 	%r122, %r52, %r3;
$L__BB0_49:
	cvt.s64.s32 	%rd45, %r122;
	mov.u64 	%rd139, %rd45;
	@%p17 bra 	$L__BB0_51;
	mul.wide.s32 	%rd113, %r122, 4;
	add.s64 	%rd46, %rd4, %rd113;
	ld.global.s32 	%rd139, [%rd46];
$L__BB0_51:
	@%p29 bra 	$L__BB0_64;
	cvt.u32.u64 	%r96, %rd45;
	mul.lo.s32 	%r97, %r96, %r3;
	sub.s32 	%r98, %r52, %r97;
	mul.lo.s64 	%rd114, %rd139, %rd15;
	cvt.s64.s32 	%rd115, %r98;
	add.s64 	%rd116, %rd114, %rd115;
	mul.lo.s64 	%rd117, %rd116, %rd16;
	shl.b64 	%rd118, %rd117, 2;
	add.s64 	%rd49, %rd3, %rd118;
	setp.eq.s32 	%p41, %r10, 0;
	mul.wide.s32 	%rd119, %r25, 4;
	add.s64 	%rd50, %rd49, %rd119;
	mov.f32 	%f216, 0f00000000;
	@%p41 bra 	$L__BB0_54;
	ld.global.f32 	%f216, [%rd50];
$L__BB0_54:
	add.f32 	%f146, %f216, %f199;
	st.global.f32 	[%rd50], %f146;
	or.b32  	%r99, %r25, 1;
	setp.ge.s32 	%p42, %r99, %r1;
	@%p42 bra 	$L__BB0_64;
	mov.f32 	%f217, 0f00000000;
	@%p41 bra 	$L__BB0_57;
	ld.global.f32 	%f217, [%rd50+4];
$L__BB0_57:
	add.f32 	%f148, %f217, %f198;
	st.global.f32 	[%rd50+4], %f148;
	or.b32  	%r100, %r25, 2;
	setp.ge.s32 	%p44, %r100, %r1;
	@%p44 bra 	$L__BB0_64;
	mov.f32 	%f218, 0f00000000;
	@%p41 bra 	$L__BB0_60;
	ld.global.f32 	%f218, [%rd50+8];
$L__BB0_60:
	add.f32 	%f150, %f218, %f197;
	st.global.f32 	[%rd50+8], %f150;
	or.b32  	%r101, %r25, 3;
	setp.ge.s32 	%p46, %r101, %r1;
	@%p46 bra 	$L__BB0_64;
	mov.f32 	%f219, 0f00000000;
	@%p41 bra 	$L__BB0_63;
	ld.global.f32 	%f219, [%rd50+12];
$L__BB0_63:
	add.f32 	%f152, %f219, %f196;
	st.global.f32 	[%rd50+12], %f152;
$L__BB0_64:
	or.b32  	%r55, %r26, 3;
	setp.ge.s32 	%p48, %r55, %r11;
	@%p48 bra 	$L__BB0_3;
	mov.u32 	%r123, %r55;
	@%p59 bra 	$L__BB0_67;
	div.s32 	%r123, %r55, %r3;
$L__BB0_67:
	cvt.s64.s32 	%rd51, %r123;
	mov.u64 	%rd140, %rd51;
	@%p17 bra 	$L__BB0_69;
	mul.wide.s32 	%rd122, %r123, 4;
	add.s64 	%rd52, %rd4, %rd122;
	ld.global.s32 	%rd140, [%rd52];
$L__BB0_69:
	@%p29 bra 	$L__BB0_3;
	cvt.u32.u64 	%r102, %rd51;
	mul.lo.s32 	%r103, %r102, %r3;
	sub.s32 	%r104, %r55, %r103;
	mul.lo.s64 	%rd123, %rd140, %rd15;
	cvt.s64.s32 	%rd124, %r104;
	add.s64 	%rd125, %rd123, %rd124;
	mul.lo.s64 	%rd126, %rd125, %rd16;
	shl.b64 	%rd127, %rd126, 2;
	add.s64 	%rd55, %rd3, %rd127;
	setp.eq.s32 	%p52, %r10, 0;
	mul.wide.s32 	%rd128, %r25, 4;
	add.s64 	%rd56, %rd55, %rd128;
	mov.f32 	%f220, 0f00000000;
	@%p52 bra 	$L__BB0_72;
	ld.global.f32 	%f220, [%rd56];
$L__BB0_72:
	add.f32 	%f154, %f220, %f208;
	st.global.f32 	[%rd56], %f154;
	or.b32  	%r105, %r25, 1;
	setp.ge.s32 	%p53, %r105, %r1;
	@%p53 bra 	$L__BB0_3;
	mov.f32 	%f221, 0f00000000;
	@%p52 bra 	$L__BB0_75;
	ld.global.f32 	%f221, [%rd56+4];
$L__BB0_75:
	add.f32 	%f156, %f221, %f209;
	st.global.f32 	[%rd56+4], %f156;
	or.b32  	%r106, %r25, 2;
	setp.ge.s32 	%p55, %r106, %r1;
	@%p55 bra 	$L__BB0_3;
	mov.f32 	%f222, 0f00000000;
	@%p52 bra 	$L__BB0_78;
	ld.global.f32 	%f222, [%rd56+8];
$L__BB0_78:
	add.f32 	%f158, %f222, %f210;
	st.global.f32 	[%rd56+8], %f158;
	or.b32  	%r107, %r25, 3;
	setp.ge.s32 	%p57, %r107, %r1;
	@%p57 bra 	$L__BB0_3;
	mov.f32 	%f223, 0f00000000;
	@%p52 bra 	$L__BB0_81;
	ld.global.f32 	%f223, [%rd56+12];
$L__BB0_81:
	add.f32 	%f160, %f223, %f211;
	st.global.f32 	[%rd56+12], %f160;
$L__BB0_3:
	bar.sync 	0;
	ret;
}
.visible .entry gpu_sum(
	.param .align 8 .b8 gpu_sum_param_0[24],
	.param .u32 gpu_sum_param_1
)
{
	.reg .pred 	%p<5>;
	.reg .b32 	%r<12>;
	.reg .f32 	%f<27>;
	.reg .b64 	%rd<24>;
	.shared .align 4 .b8 gpu_sum_body_$_s[256];
	ld.param.u32 	%r7, [gpu_sum_param_1];
	mov.u32 	%r8, %ctaid.x;
	add.s32 	%r1, %r8, %r7;
	ld.param.u64 	%rd8, [gpu_sum_param_0];
	cvta.to.global.u64 	%rd9, %rd8;
	ld.param.u64 	%rd10, [gpu_sum_param_0+8];
	cvta.to.global.u64 	%rd1, %rd10;
	ld.param.u32 	%r2, [gpu_sum_param_0+16];
	mov.u32 	%r3, %tid.x;
	shl.b32 	%r4, %r1, 10;
	cvt.s64.s32 	%rd11, %r4;
	cvt.u64.u32 	%rd2, %r3;
	or.b64  	%rd12, %rd11, %rd2;
	shl.b64 	%rd13, %rd12, 2;
	add.s64 	%rd22, %rd9, %rd13;
	mov.f32 	%f25, 0f00000000;
	mov.u32 	%r11, %r3;
	bra.uni 	$L__BB1_1;
$L__BB1_3:
	add.s32 	%r6, %r11, 64;
	add.s64 	%rd22, %rd22, 256;
	setp.lt.u32 	%p2, %r11, 960;
	mov.u32 	%r11, %r6;
	@%p2 bra 	$L__BB1_1;
	bra.uni 	$L__BB1_4;
$L__BB1_1:
	add.s32 	%r9, %r4, %r11;
	setp.ge.s32 	%p1, %r9, %r2;
	@%p1 bra 	$L__BB1_3;
	ld.global.f32 	%f7, [%rd22];
	add.f32 	%f25, %f25, %f7;
	bra.uni 	$L__BB1_3;
$L__BB1_4:
	shl.b64 	%rd14, %rd2, 2;
	mov.u64 	%rd15, gpu_sum_body_$_s;
	add.s64 	%rd16, %rd15, %rd14;
	st.shared.f32 	[%rd16], %f25;
	bar.sync 	0;
	setp.ne.s32 	%p3, %r3, 0;
	@%p3 bra 	$L__BB1_8;
	mov.f32 	%f26, 0f00000000;
	mov.u64 	%rd23, 0;
$L__BB1_6:
	add.s64 	%rd19, %rd15, %rd23;
	ld.shared.f32 	%f9, [%rd19];
	add.f32 	%f10, %f26, %f9;
	ld.shared.f32 	%f11, [%rd19+4];
	add.f32 	%f12, %f10, %f11;
	ld.shared.f32 	%f13, [%rd19+8];
	add.f32 	%f14, %f12, %f13;
	ld.shared.f32 	%f15, [%rd19+12];
	add.f32 	%f16, %f14, %f15;
	ld.shared.f32 	%f17, [%rd19+16];
	add.f32 	%f18, %f16, %f17;
	ld.shared.f32 	%f19, [%rd19+20];
	add.f32 	%f20, %f18, %f19;
	ld.shared.f32 	%f21, [%rd19+24];
	add.f32 	%f22, %f20, %f21;
	ld.shared.f32 	%f23, [%rd19+28];
	add.f32 	%f26, %f22, %f23;
	add.s64 	%rd23, %rd23, 32;
	cvt.u32.u64 	%r10, %rd23;
	setp.eq.s32 	%p4, %r10, 256;
	@%p4 bra 	$L__BB1_7;
	bra.uni 	$L__BB1_6;
$L__BB1_7:
	mul.wide.s32 	%rd20, %r1, 4;
	add.s64 	%rd21, %rd1, %rd20;
	st.global.f32 	[%rd21], %f26;
$L__BB1_8:
	bar.sync 	0;
	ret;
}
)PTX"
