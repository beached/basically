' ----------------------------------------------------------------------------
' Floating-point to text (Żmij)
' Ported from Żmij (https://github.com/vitaut/zmij), Boost Software License 1.0 / MIT License,
' Copyright (c) 2025 - present, Victor Zverovich
' ----------------------------------------------------------------------------

namespace std.__zmij
	' Precomputed 128-bit significands of 10**k for k in [-307, 341]
	const pow10_hi = {
		&H8fd0c16206306babu, &Hb3c4f1ba87bc8696u, &He0b62e2929aba83cu, &H8c71dcd9ba0b4925u, &Haf8e5410288e1b6fu, &Hdb71e91432b1a24au, &H892731ac9faf056eu, &Hab70fe17c79ac6cau,
		&Hd64d3d9db981787du, &H85f0468293f0eb4eu, &Ha76c582338ed2621u, &Hd1476e2c07286faau, &H82cca4db847945cau, &Ha37fce126597973cu, &Hcc5fc196fefd7d0cu, &Hff77b1fcbebcdc4fu,
		&H9faacf3df73609b1u, &Hc795830d75038c1du, &Hf97ae3d0d2446f25u, &H9becce62836ac577u, &Hc2e801fb244576d5u, &Hf3a20279ed56d48au, &H9845418c345644d6u, &Hbe5691ef416bd60cu,
		&Hedec366b11c6cb8fu, &H94b3a202eb1c3f39u, &Hb9e08a83a5e34f07u, &He858ad248f5c22c9u, &H91376c36d99995beu, &Hb58547448ffffb2du, &He2e69915b3fff9f9u, &H8dd01fad907ffc3bu,
		&Hb1442798f49ffb4au, &Hdd95317f31c7fa1du, &H8a7d3eef7f1cfc52u, &Had1c8eab5ee43b66u, &Hd863b256369d4a40u, &H873e4f75e2224e68u, &Ha90de3535aaae202u, &Hd3515c2831559a83u,
		&H8412d9991ed58091u, &Ha5178fff668ae0b6u, &Hce5d73ff402d98e3u, &H80fa687f881c7f8eu, &Ha139029f6a239f72u, &Hc987434744ac874eu, &Hfbe9141915d7a922u, &H9d71ac8fada6c9b5u,
		&Hc4ce17b399107c22u, &Hf6019da07f549b2bu, &H99c102844f94e0fbu, &Hc0314325637a1939u, &Hf03d93eebc589f88u, &H96267c7535b763b5u, &Hbbb01b9283253ca2u, &Hea9c227723ee8bcbu,
		&H92a1958a7675175fu, &Hb749faed14125d36u, &He51c79a85916f484u, &H8f31cc0937ae58d2u, &Hb2fe3f0b8599ef07u, &Hdfbdcece67006ac9u, &H8bd6a141006042bdu, &Haecc49914078536du,
		&Hda7f5bf590966848u, &H888f99797a5e012du, &Haab37fd7d8f58178u, &Hd5605fcdcf32e1d6u, &H855c3be0a17fcd26u, &Ha6b34ad8c9dfc06fu, &Hd0601d8efc57b08bu, &H823c12795db6ce57u,
		&Ha2cb1717b52481edu, &Hcb7ddcdda26da268u, &Hfe5d54150b090b02u, &H9efa548d26e5a6e1u, &Hc6b8e9b0709f109au, &Hf867241c8cc6d4c0u, &H9b407691d7fc44f8u, &Hc21094364dfb5636u,
		&Hf294b943e17a2bc4u, &H979cf3ca6cec5b5au, &Hbd8430bd08277231u, &Hece53cec4a314ebdu, &H940f4613ae5ed136u, &Hb913179899f68584u, &He757dd7ec07426e5u, &H9096ea6f3848984fu,
		&Hb4bca50b065abe63u, &He1ebce4dc7f16dfbu, &H8d3360f09cf6e4bdu, &Hb080392cc4349decu, &Hdca04777f541c567u, &H89e42caaf9491b60u, &Hac5d37d5b79b6239u, &Hd77485cb25823ac7u,
		&H86a8d39ef77164bcu, &Ha8530886b54dbdebu, &Hd267caa862a12d66u, &H8380dea93da4bc60u, &Ha46116538d0deb78u, &Hcd795be870516656u, &H806bd9714632dff6u, &Ha086cfcd97bf97f3u,
		&Hc8a883c0fdaf7df0u, &Hfad2a4b13d1b5d6cu, &H9cc3a6eec6311a63u, &Hc3f490aa77bd60fcu, &Hf4f1b4d515acb93bu, &H991711052d8bf3c5u, &Hbf5cd54678eef0b6u, &Hef340a98172aace4u,
		&H9580869f0e7aac0eu, &Hbae0a846d2195712u, &He998d258869facd7u, &H91ff83775423cc06u, &Hb67f6455292cbf08u, &He41f3d6a7377eecau, &H8e938662882af53eu, &Hb23867fb2a35b28du,
		&Hdec681f9f4c31f31u, &H8b3c113c38f9f37eu, &Hae0b158b4738705eu, &Hd98ddaee19068c76u, &H87f8a8d4cfa417c9u, &Ha9f6d30a038d1dbcu, &Hd47487cc8470652bu, &H84c8d4dfd2c63f3bu,
		&Ha5fb0a17c777cf09u, &Hcf79cc9db955c2ccu, &H81ac1fe293d599bfu, &Ha21727db38cb002fu, &Hca9cf1d206fdc03bu, &Hfd442e4688bd304au, &H9e4a9cec15763e2eu, &Hc5dd44271ad3cdbau,
		&Hf7549530e188c128u, &H9a94dd3e8cf578b9u, &Hc13a148e3032d6e7u, &Hf18899b1bc3f8ca1u, &H96f5600f15a7b7e5u, &Hbcb2b812db11a5deu, &Hebdf661791d60f56u, &H936b9fcebb25c995u,
		&Hb84687c269ef3bfbu, &He65829b3046b0afau, &H8ff71a0fe2c2e6dcu, &Hb3f4e093db73a093u, &He0f218b8d25088b8u, &H8c974f7383725573u, &Hafbd2350644eeacfu, &Hdbac6c247d62a583u,
		&H894bc396ce5da772u, &Hab9eb47c81f5114fu, &Hd686619ba27255a2u, &H8613fd0145877585u, &Ha798fc4196e952e7u, &Hd17f3b51fca3a7a0u, &H82ef85133de648c4u, &Ha3ab66580d5fdaf5u,
		&Hcc963fee10b7d1b3u, &Hffbbcfe994e5c61fu, &H9fd561f1fd0f9bd3u, &Hc7caba6e7c5382c8u, &Hf9bd690a1b68637bu, &H9c1661a651213e2du, &Hc31bfa0fe5698db8u, &Hf3e2f893dec3f126u,
		&H986ddb5c6b3a76b7u, &Hbe89523386091465u, &Hee2ba6c0678b597fu, &H94db483840b717efu, &Hba121a4650e4ddebu, &He896a0d7e51e1566u, &H915e2486ef32cd60u, &Hb5b5ada8aaff80b8u,
		&He3231912d5bf60e6u, &H8df5efabc5979c8fu, &Hb1736b96b6fd83b3u, &Hddd0467c64bce4a0u, &H8aa22c0dbef60ee4u, &Had4ab7112eb3929du, &Hd89d64d57a607744u, &H87625f056c7c4a8bu,
		&Ha93af6c6c79b5d2du, &Hd389b47879823479u, &H843610cb4bf160cbu, &Ha54394fe1eedb8feu, &Hce947a3da6a9273eu, &H811ccc668829b887u, &Ha163ff802a3426a8u, &Hc9bcff6034c13052u,
		&Hfc2c3f3841f17c67u, &H9d9ba7832936edc0u, &Hc5029163f384a931u, &Hf64335bcf065d37du, &H99ea0196163fa42eu, &Hc06481fb9bcf8d39u, &Hf07da27a82c37088u, &H964e858c91ba2655u,
		&Hbbe226efb628afeau, &Headab0aba3b2dbe5u, &H92c8ae6b464fc96fu, &Hb77ada0617e3bbcbu, &He55990879ddcaabdu, &H8f57fa54c2a9eab6u, &Hb32df8e9f3546564u, &Hdff9772470297ebdu,
		&H8bfbea76c619ef36u, &Haefae51477a06b03u, &Hdab99e59958885c4u, &H88b402f7fd75539bu, &Haae103b5fcd2a881u, &Hd59944a37c0752a2u, &H857fcae62d8493a5u, &Ha6dfbd9fb8e5b88eu,
		&Hd097ad07a71f26b2u, &H825ecc24c873782fu, &Ha2f67f2dfa90563bu, &Hcbb41ef979346bcau, &Hfea126b7d78186bcu, &H9f24b832e6b0f436u, &Hc6ede63fa05d3143u, &Hf8a95fcf88747d94u,
		&H9b69dbe1b548ce7cu, &Hc24452da229b021bu, &Hf2d56790ab41c2a2u, &H97c560ba6b0919a5u, &Hbdb6b8e905cb600fu, &Hed246723473e3813u, &H9436c0760c86e30bu, &Hb94470938fa89bceu,
		&He7958cb87392c2c2u, &H90bd77f3483bb9b9u, &Hb4ecd5f01a4aa828u, &He2280b6c20dd5232u, &H8d590723948a535fu, &Hb0af48ec79ace837u, &Hdcdb1b2798182244u, &H8a08f0f8bf0f156bu,
		&Hac8b2d36eed2dac5u, &Hd7adf884aa879177u, &H86ccbb52ea94baeau, &Ha87fea27a539e9a5u, &Hd29fe4b18e88640eu, &H83a3eeeef9153e89u, &Ha48ceaaab75a8e2bu, &Hcdb02555653131b6u,
		&H808e17555f3ebf11u, &Ha0b19d2ab70e6ed6u, &Hc8de047564d20a8bu, &Hfb158592be068d2eu, &H9ced737bb6c4183du, &Hc428d05aa4751e4cu, &Hf53304714d9265dfu, &H993fe2c6d07b7fabu,
		&Hbf8fdb78849a5f96u, &Hef73d256a5c0f77cu, &H95a8637627989aadu, &Hbb127c53b17ec159u, &He9d71b689dde71afu, &H9226712162ab070du, &Hb6b00d69bb55c8d1u, &He45c10c42a2b3b05u,
		&H8eb98a7a9a5b04e3u, &Hb267ed1940f1c61cu, &Hdf01e85f912e37a3u, &H8b61313bbabce2c6u, &Hae397d8aa96c1b77u, &Hd9c7dced53c72255u, &H881cea14545c7575u, &Haa242499697392d2u,
		&Hd4ad2dbfc3d07787u, &H84ec3c97da624ab4u, &Ha6274bbdd0fadd61u, &Hcfb11ead453994bau, &H81ceb32c4b43fcf4u, &Ha2425ff75e14fc31u, &Hcad2f7f5359a3b3eu, &Hfd87b5f28300ca0du,
		&H9e74d1b791e07e48u, &Hc612062576589ddau, &Hf79687aed3eec551u, &H9abe14cd44753b52u, &Hc16d9a0095928a27u, &Hf1c90080baf72cb1u, &H971da05074da7beeu, &Hbce5086492111aeau,
		&Hec1e4a7db69561a5u, &H9392ee8e921d5d07u, &Hb877aa3236a4b449u, &He69594bec44de15bu, &H901d7cf73ab0acd9u, &Hb424dc35095cd80fu, &He12e13424bb40e13u, &H8cbccc096f5088cbu,
		&Hafebff0bcb24aafeu, &Hdbe6fecebdedd5beu, &H89705f4136b4a597u, &Habcc77118461cefcu, &Hd6bf94d5e57a42bcu, &H8637bd05af6c69b5u, &Ha7c5ac471b478423u, &Hd1b71758e219652bu,
		&H83126e978d4fdf3bu, &Ha3d70a3d70a3d70au, &Hccccccccccccccccu, &H8000000000000000u, &Ha000000000000000u, &Hc800000000000000u, &Hfa00000000000000u, &H9c40000000000000u,
		&Hc350000000000000u, &Hf424000000000000u, &H9896800000000000u, &Hbebc200000000000u, &Hee6b280000000000u, &H9502f90000000000u, &Hba43b74000000000u, &He8d4a51000000000u,
		&H9184e72a00000000u, &Hb5e620f480000000u, &He35fa931a0000000u, &H8e1bc9bf04000000u, &Hb1a2bc2ec5000000u, &Hde0b6b3a76400000u, &H8ac7230489e80000u, &Had78ebc5ac620000u,
		&Hd8d726b7177a8000u, &H878678326eac9000u, &Ha968163f0a57b400u, &Hd3c21bcecceda100u, &H84595161401484a0u, &Ha56fa5b99019a5c8u, &Hcecb8f27f4200f3au, &H813f3978f8940984u,
		&Ha18f07d736b90be5u, &Hc9f2c9cd04674edeu, &Hfc6f7c4045812296u, &H9dc5ada82b70b59du, &Hc5371912364ce305u, &Hf684df56c3e01bc6u, &H9a130b963a6c115cu, &Hc097ce7bc90715b3u,
		&Hf0bdc21abb48db20u, &H96769950b50d88f4u, &Hbc143fa4e250eb31u, &Heb194f8e1ae525fdu, &H92efd1b8d0cf37beu, &Hb7abc627050305adu, &He596b7b0c643c719u, &H8f7e32ce7bea5c6fu,
		&Hb35dbf821ae4f38bu, &He0352f62a19e306eu, &H8c213d9da502de45u, &Haf298d050e4395d6u, &Hdaf3f04651d47b4cu, &H88d8762bf324cd0fu, &Hab0e93b6efee0053u, &Hd5d238a4abe98068u,
		&H85a36366eb71f041u, &Ha70c3c40a64e6c51u, &Hd0cf4b50cfe20765u, &H82818f1281ed449fu, &Ha321f2d7226895c7u, &Hcbea6f8ceb02bb39u, &Hfee50b7025c36a08u, &H9f4f2726179a2245u,
		&Hc722f0ef9d80aad6u, &Hf8ebad2b84e0d58bu, &H9b934c3b330c8577u, &Hc2781f49ffcfa6d5u, &Hf316271c7fc3908au, &H97edd871cfda3a56u, &Hbde94e8e43d0c8ecu, &Hed63a231d4c4fb27u,
		&H945e455f24fb1cf8u, &Hb975d6b6ee39e436u, &He7d34c64a9c85d44u, &H90e40fbeea1d3a4au, &Hb51d13aea4a488ddu, &He264589a4dcdab14u, &H8d7eb76070a08aecu, &Hb0de65388cc8ada8u,
		&Hdd15fe86affad912u, &H8a2dbf142dfcc7abu, &Hacb92ed9397bf996u, &Hd7e77a8f87daf7fbu, &H86f0ac99b4e8dafdu, &Ha8acd7c0222311bcu, &Hd2d80db02aabd62bu, &H83c7088e1aab65dbu,
		&Ha4b8cab1a1563f52u, &Hcde6fd5e09abcf26u, &H80b05e5ac60b6178u, &Ha0dc75f1778e39d6u, &Hc913936dd571c84cu, &Hfb5878494ace3a5fu, &H9d174b2dcec0e47bu, &Hc45d1df942711d9au,
		&Hf5746577930d6500u, &H9968bf6abbe85f20u, &Hbfc2ef456ae276e8u, &Hefb3ab16c59b14a2u, &H95d04aee3b80ece5u, &Hbb445da9ca61281fu, &Hea1575143cf97226u, &H924d692ca61be758u,
		&Hb6e0c377cfa2e12eu, &He498f455c38b997au, &H8edf98b59a373fecu, &Hb2977ee300c50fe7u, &Hdf3d5e9bc0f653e1u, &H8b865b215899f46cu, &Hae67f1e9aec07187u, &Hda01ee641a708de9u,
		&H884134fe908658b2u, &Haa51823e34a7eedeu, &Hd4e5e2cdc1d1ea96u, &H850fadc09923329eu, &Ha6539930bf6bff45u, &Hcfe87f7cef46ff16u, &H81f14fae158c5f6eu, &Ha26da3999aef7749u,
		&Hcb090c8001ab551cu, &Hfdcb4fa002162a63u, &H9e9f11c4014dda7eu, &Hc646d63501a1511du, &Hf7d88bc24209a565u, &H9ae757596946075fu, &Hc1a12d2fc3978937u, &Hf209787bb47d6b84u,
		&H9745eb4d50ce6332u, &Hbd176620a501fbffu, &Hec5d3fa8ce427affu, &H93ba47c980e98cdfu, &Hb8a8d9bbe123f017u, &He6d3102ad96cec1du, &H9043ea1ac7e41392u, &Hb454e4a179dd1877u,
		&He16a1dc9d8545e94u, &H8ce2529e2734bb1du, &Hb01ae745b101e9e4u, &Hdc21a1171d42645du, &H899504ae72497ebau, &Habfa45da0edbde69u, &Hd6f8d7509292d603u, &H865b86925b9bc5c2u,
		&Ha7f26836f282b732u, &Hd1ef0244af2364ffu, &H8335616aed761f1fu, &Ha402b9c5a8d3a6e7u, &Hcd036837130890a1u, &H802221226be55a64u, &Ha02aa96b06deb0fdu, &Hc83553c5c8965d3du,
		&Hfa42a8b73abbf48cu, &H9c69a97284b578d7u, &Hc38413cf25e2d70du, &Hf46518c2ef5b8cd1u, &H98bf2f79d5993802u, &Hbeeefb584aff8603u, &Heeaaba2e5dbf6784u, &H952ab45cfa97a0b2u,
		&Hba756174393d88dfu, &He912b9d1478ceb17u, &H91abb422ccb812eeu, &Hb616a12b7fe617aau, &He39c49765fdf9d94u, &H8e41ade9fbebc27du, &Hb1d219647ae6b31cu, &Hde469fbd99a05fe3u,
		&H8aec23d680043beeu, &Hada72ccc20054ae9u, &Hd910f7ff28069da4u, &H87aa9aff79042286u, &Ha99541bf57452b28u, &Hd3fa922f2d1675f2u, &H847c9b5d7c2e09b7u, &Ha59bc234db398c25u,
		&Hcf02b2c21207ef2eu, &H8161afb94b44f57du, &Ha1ba1ba79e1632dcu, &Hca28a291859bbf93u, &Hfcb2cb35e702af78u, &H9defbf01b061adabu, &Hc56baec21c7a1916u, &Hf6c69a72a3989f5bu,
		&H9a3c2087a63f6399u, &Hc0cb28a98fcf3c7fu, &Hf0fdf2d3f3c30b9fu, &H969eb7c47859e743u, &Hbc4665b596706114u, &Heb57ff22fc0c7959u, &H9316ff75dd87cbd8u, &Hb7dcbf5354e9beceu,
		&He5d3ef282a242e81u, &H8fa475791a569d10u, &Hb38d92d760ec4455u, &He070f78d3927556au, &H8c469ab843b89562u, &Haf58416654a6babbu, &Hdb2e51bfe9d0696au, &H88fcf317f22241e2u,
		&Hab3c2fddeeaad25au, &Hd60b3bd56a5586f1u, &H85c7056562757456u, &Ha738c6bebb12d16cu, &Hd106f86e69d785c7u, &H82a45b450226b39cu, &Ha34d721642b06084u, &Hcc20ce9bd35c78a5u,
		&Hff290242c83396ceu, &H9f79a169bd203e41u, &Hc75809c42c684dd1u, &Hf92e0c3537826145u, &H9bbcc7a142b17ccbu, &Hc2abf989935ddbfeu, &Hf356f7ebf83552feu, &H98165af37b2153deu,
		&Hbe1bf1b059e9a8d6u, &Heda2ee1c7064130cu, &H9485d4d1c63e8be7u, &Hb9a74a0637ce2ee1u, &He8111c87c5c1ba99u, &H910ab1d4db9914a0u, &Hb54d5e4a127f59c8u, &He2a0b5dc971f303au,
		&H8da471a9de737e24u, &Hb10d8e1456105dadu, &Hdd50f1996b947518u, &H8a5296ffe33cc92fu, &Hace73cbfdc0bfb7bu, &Hd8210befd30efa5au, &H8714a775e3e95c78u, &Ha8d9d1535ce3b396u,
		&Hd31045a8341ca07cu, &H83ea2b892091e44du, &Ha4e4b66b68b65d60u, &Hce1de40642e3f4b9u, &H80d2ae83e9ce78f3u, &Ha1075a24e4421730u, &Hc94930ae1d529cfcu, &Hfb9b7cd9a4a7443cu,
		&H9d412e0806e88aa5u, &Hc491798a08a2ad4eu, &Hf5b5d7ec8acb58a2u, &H9991a6f3d6bf1765u, &Hbff610b0cc6edd3fu, &Heff394dcff8a948eu, &H95f83d0a1fb69cd9u, &Hbb764c4ca7a4440fu,
		&Hea53df5fd18d5513u, &H92746b9be2f8552cu, &Hb7118682dbb66a77u, &He4d5e82392a40515u, &H8f05b1163ba6832du, &Hb2c71d5bca9023f8u, &Hdf78e4b2bd342cf6u, &H8bab8eefb6409c1au,
		&Hae9672aba3d0c320u, &Hda3c0f568cc4f3e8u, &H8865899617fb1871u, &Haa7eebfb9df9de8du, &Hd51ea6fa85785631u, &H8533285c936b35deu, &Ha67ff273b8460356u, &Hd01fef10a657842cu,
		&H8213f56a67f6b29bu, &Ha298f2c501f45f42u, &Hcb3f2f7642717713u, &Hfe0efb53d30dd4d7u, &H9ec95d1463e8a506u, &Hc67bb4597ce2ce48u, &Hf81aa16fdc1b81dau, &H9b10a4e5e9913128u,
		&Hc1d4ce1f63f57d72u, &Hf24a01a73cf2dccfu, &H976e41088617ca01u, &Hbd49d14aa79dbc82u, &Hec9c459d51852ba2u, &H93e1ab8252f33b45u, &Hb8da1662e7b00a17u, &He7109bfba19c0c9du,
		&H906a617d450187e2u, &Hb484f9dc9641e9dau, &He1a63853bbd26451u, &H8d07e33455637eb2u, &Hb049dc016abc5e5fu, &Hdc5c5301c56b75f7u, &H89b9b3e11b6329bau, &Hac2820d9623bf429u,
		&Hd732290fbacaf133u, &H867f59a9d4bed6c0u, &Ha81f301449ee8c70u, &Hd226fc195c6a2f8cu, &H83585d8fd9c25db7u, &Ha42e74f3d032f525u, &Hcd3a1230c43fb26fu, &H80444b5e7aa7cf85u,
		&Ha0555e361951c366u, &Hc86ab5c39fa63440u, &Hfa856334878fc150u, &H9c935e00d4b9d8d2u, &Hc3b8358109e84f07u, &Hf4a642e14c6262c8u, &H98e7e9cccfbd7dbdu, &Hbf21e44003acdd2cu,
		&Heeea5d5004981478u, &H95527a5202df0ccbu, &Hbaa718e68396cffdu, &He950df20247c83fdu, &H91d28b7416cdd27eu, &Hb6472e511c81471du, &He3d8f9e563a198e5u, &H8e679c2f5e44ff8fu,
		&Hb201833b35d63f73u, &Hde81e40a034bcf4fu, &H8b112e86420f6191u, &Hadd57a27d29339f6u, &Hd94ad8b1c7380874u, &H87cec76f1c830548u, &Ha9c2794ae3a3c69au, &Hd433179d9c8cb841u,
		&H849feec281d7f328u, &Ha5c7ea73224deff3u, &Hcf39e50feae16befu, &H81842f29f2cce375u, &Ha1e53af46f801c53u, &Hca5e89b18b602368u, &Hfcf62c1dee382c42u, &H9e19db92b4e31ba9u,
		&Hc5a05277621be293u, &Hf70867153aa2db38u, &H9a65406d44a5c903u, &Hc0fe908895cf3b44u, &Hf13e34aabb430a15u, &H96c6e0eab509e64du, &Hbc789925624c5fe0u, &Heb96bf6ebadf77d8u,
		&H933e37a534cbaae7u, &Hb80dc58e81fe95a1u, &He61136f2227e3b09u, &H8fcac257558ee4e6u, &Hb3bd72ed2af29e1fu, &He0accfa875af45a7u, &H8c6c01c9498d8b88u, &Haf87023b9bf0ee6au,
		&Hdb68c2ca82ed2a05u
	} as UInt64[const 649]

	const pow10_lo = {
		&Ha5d3b6d479f8e056u, &H8f48a4899877186cu, &H331acdabfe94de87u, &H9ff0c08b7f1d0b14u, &H07ecf0ae5ee44dd9u, &Hc9e82cd9f69d6150u, &Hbe311c083a225cd2u, &H6dbd630a48aaf406u,
		&H092cbbccdad5b108u, &H25bbf56008c58ea5u, &Haf2af2b80af6f24eu, &H1af5af660db4aee1u, &H50d98d9fc890ed4du, &He50ff107bab528a0u, &H1e53ed49a96272c8u, &H25e8e89c13bb0f7au,
		&H77b191618c54e9acu, &Hd59df5b9ef6a2417u, &H4b0573286b44ad1du, &H4ee367f9430aec32u, &H229c41f793cda73fu, &H6b43527578c1110fu, &H830a13896b78aaa9u, &H23cc986bc656d553u,
		&H2cbfbe86b7ec8aa8u, &H7bf7d71432f3d6a9u, &Hdaf5ccd93fb0cc53u, &Hd1b3400f8f9cff68u, &H23100809b9c21fa1u, &Habd40a0c2832a78au, &H16c90c8f323f516cu, &Hae3da7d97f6792e3u,
		&H99cd11cfdf41779cu, &H40405643d711d583u, &H482835ea666b2572u, &Hda3243650005eecfu, &H90bed43e40076a82u, &H5a7744a6e804a291u, &H711515d0a205cb36u, &H0d5a5b44ca873e03u,
		&He858790afe9486c2u, &H626e974dbe39a872u, &Hfb0a3d212dc8128fu, &H7ce66634bc9d0b99u, &H1c1fffc1ebc44e80u, &Ha327ffb266b56220u, &H4bf1ff9f0062baa8u, &H6f773fc3603db4a9u,
		&Hcb550fb4384d21d3u, &H7e2a53a146606a48u, &H2eda7444cbfc426du, &Hfa911155fefb5308u, &H793555ab7eba27cau, &H4bc1558b2f3458deu, &H9eb1aaedfb016f16u, &H465e15a979c1cadcu,
		&H0bfacd89ec191ec9u, &Hcef980ec671f667bu, &H82b7e12780e7401au, &Hd1b2ecb8b0908810u, &H861fa7e6dcb4aa15u, &H67a791e093e1d49au, &He0c8bb2c5c6d24e0u, &H58fae9f773886e18u,
		&Haf39a475506a899eu, &H6d8406c952429603u, &Hc8e5087ba6d33b83u, &Hfb1e4a9a90880a64u, &H5cf2eea09a55067fu, &Hf42faa48c0ea481eu, &Hf13b94daf124da26u, &H76c53d08d6b70858u,
		&H54768c4b0c64ca6eu, &Ha9942f5dcf7dfd09u, &Hd3f93b35435d7c4cu, &Hc47bc5014a1a6dafu, &H359ab6419ca1091bu, &Hc30163d203c94b62u, &H79e0de63425dcf1du, &H985915fc12f542e4u,
		&H3e6f5b7b17b2939du, &Ha705992ceecf9c42u, &H50c6ff782a838353u, &Ha4f8bf5635246428u, &H871b7795e136be99u, &H28e2557b59846e3fu, &H331aeada2fe589cfu, &H3ff0d2c85def7621u,
		&H0fed077a756b53a9u, &Hd3e8495912c62894u, &H64712dd7abbbd95cu, &Hbd8d794d96aacfb3u, &Hecf0d7a0fc5583a0u, &Hf41686c49db57244u, &H311c2875c522ced5u, &H7d633293366b828bu,
		&Hae5dff9c02033197u, &Hd9f57f830283fdfcu, &Hd072df63c324fd7bu, &H4247cb9e59f71e6du, &H52d9be85f074e608u, &H67902e276c921f8bu, &H00ba1cd8a3db53b6u, &H80e8a40eccd228a4u,
		&H6122cd128006b2cdu, &H796b805720085f81u, &Hcbe3303674053bb0u, &Hbedbfc4411068a9cu, &Hee92fb5515482d44u, &H751bdd152d4d1c4au, &Hd262d45a78a0635du, &H86fb897116c87c34u,
		&Hd45d35e6ae3d4da0u, &H8974836059cca109u, &H2bd1a438703fc94bu, &H7b6306a34627ddcfu, &H1a3bc84c17b1d542u, &H20caba5f1d9e4a93u, &H547eb47b7282ee9cu, &He99e619a4f23aa43u,
		&H6405fa00e2ec94d4u, &Hde83bc408dd3dd04u, &H9624ab50b148d445u, &H3badd624dd9b0957u, &He54ca5d70a80e5d6u, &H5e9fcf4ccd211f4cu, &H7647c3200069671fu, &H29ecd9f40041e073u,
		&Hf468107100525890u, &H7182148d4066eeb4u, &Hc6f14cd848405530u, &Hb8ada00e5a506a7cu, &Ha6d90811f0e4851cu, &H908f4a166d1da663u, &H9a598e4e043287feu, &H40eff1e1853f29fdu,
		&Hd12bee59e68ef47cu, &H82bb74f8301958ceu, &He36a52363c1faf01u, &Hdc44e6c3cb279ac1u, &H29ab103a5ef8c0b9u, &H7415d448f6b6f0e7u, &H111b495b3464ad21u, &Hcab10dd900beec34u,
		&H3d5d514f40eea742u, &H0cb4a5a3112a5112u, &H47f0e785eaba72abu, &H59ed216765690f56u, &H306869c13ec3532cu, &H1e414218c73a13fbu, &He5d1929ef90898fau, &Hdf45f746b74abf39u,
		&H6b8bba8c328eb783u, &H066ea92f3f326564u, &Hc80a537b0efefebdu, &Hbd06742ce95f5f36u, &H2c48113823b73704u, &Hf75a15862ca504c5u, &H9a984d73dbe722fbu, &Hc13e60d0d2e0ebbau,
		&H318df905079926a8u, &Hfdf17746497f7052u, &Hfeb6ea8bedefa633u, &Hfe64a52ee96b8fc0u, &H3dfdce7aa3c673b0u, &H06bea10ca65c084eu, &H486e494fcff30a62u, &H5a89dba3c3efccfau,
		&Hf89629465a75e01cu, &Hf6bbb397f1135823u, &H746aa07ded582e2cu, &Ha8c2a44eb4571cdcu, &H92f34d62616ce413u, &H77b020baf9c81d17u, &H0ace1474dc1d122eu, &H0d819992132456bau,
		&H10e1fff697ed6c69u, &Hca8d3ffa1ef463c1u, &Hbd308ff8a6b17cb2u, &Hac7cb3f6d05ddbdeu, &H6bcdf07a423aa96bu, &H86c16c98d2c953c6u, &He871c7bf077ba8b7u, &H11471cd764ad4972u,
		&Hd598e40d3dd89bcfu, &H4aff1d108d4ec2c3u, &Hcedf722a585139bau, &Hc2974eb4ee658828u, &H733d226229feea32u, &H0806357d5a3f525fu, &Hca07c2dcb0cf26f7u, &Hfc89b393dd02f0b5u,
		&Hbbac2078d443ace2u, &Hd54b944b84aa4c0du, &H0a9e795e65d4df11u, &H4d4617b5ff4a16d5u, &H504bced1bf8e4e45u, &He45ec2862f71e1d6u, &H5d767327bb4e5a4cu, &H3a6a07f8d510f86fu,
		&H890489f70a55368bu, &H2b45ac74ccea842eu, &H3b0b8bc90012929du, &H09ce6ebb40173744u, &Hcc420a6a101d0515u, &H9fa946824a12232du, &H47939822dc96abf9u, &H59787e2b93bc56f7u,
		&H57eb4edb3c55b65au, &Hede622920b6b23f1u, &He95fab368e45ecedu, &H11dbcb0218ebb414u, &Hd652bdc29f26a119u, &H4be76d3346f0495fu, &H6f70a4400c562ddbu, &Hcb4ccd500f6bb952u,
		&H7e2000a41346a7a7u, &H8ed400668c0c28c8u, &H728900802f0f32fau, &H4f2b40a03ad2ffb9u, &He2f610c84987bfa8u, &H0dd9ca7d2df4d7c9u, &H91503d1c79720dbbu, &H75a44c6397ce912au,
		&Hc986afbe3ee11abau, &Hfbe85badce996168u, &Hfae27299423fb9c3u, &Hdccd879fc967d41au, &H5400e987bbc1c920u, &H290123e9aab23b68u, &Hf9a0b6720aaf6521u, &Hf808e40e8d5b3e69u,
		&Hb60b1d1230b20e04u, &Hb1c6f22b5e6f48c2u, &H1e38aeb6360b1af3u, &H25c6da63c38de1b0u, &H579c487e5a38ad0eu, &H2d835a9df0c6d851u, &Hf8e431456cf88e65u, &H1b8e9ecb641b58ffu,
		&He272467e3d222f3fu, &H5b0ed81dcc6abb0fu, &H98e947129fc2b4e9u, &H3f2398d747b36224u, &H8eec7f0d19a03aadu, &H1953cf68300424acu, &H5fa8c3423c052dd7u, &H3792f412cb06794du,
		&He2bbd88bbee40bd0u, &H5b6aceaeae9d0ec4u, &Hf245825a5a445275u, &Heed6e2f0f0d56712u, &H55464dd69685606bu, &Haa97e14c3c26b886u, &Hd53dd99f4b3066a8u, &He546a8038efe4029u,
		&Hde98520472bdd033u, &H963e66858f6d4440u, &Hdde7001379a44aa8u, &H5560c018580d5d52u, &Haab8f01e6e10b4a6u, &Hcab3961304ca70e8u, &H3d607b97c5fd0d22u, &H8cb89a7db77c506au,
		&H77f3608e92adb242u, &H55f038b237591ed3u, &H6b6c46dec52f6688u, &H2323ac4b3b3da015u, &Habec975e0a0d081au, &H96e7bd358c904a21u, &H7e50d64177da2e54u, &Hdde50bd1d5d0b9e9u,
		&H955e4ec64b44e864u, &Hbd5af13bef0b113eu, &Hecb1ad8aeacdd58eu, &H67de18eda5814af2u, &H80eacf948770ced7u, &Ha1258379a94d028du, &H096ee45813a04330u, &H8bca9d6e188853fcu,
		&H775ea264cf55347du, &H95364afe032a819du, &H3a83ddbd83f52204u, &Hc4926a9672793542u, &H75b7053c0f178293u, &H5324c68b12dd6338u, &Hd3f6fc16ebca5e03u, &H88f4bb1ca6bcf584u,
		&H2b31e9e3d06c32e5u, &H3aff322e62439fcfu, &H09befeb9fad487c2u, &H4c2ebe687989a9b3u, &H0f9d37014bf60a10u, &H538484c19ef38c94u, &H2865a5f206b06fb9u, &Hf93f87b7442e45d3u,
		&Hf78f69a51539d748u, &Hb573440e5a884d1bu, &H31680a88f8953030u, &Hfdc20d2b36ba7c3du, &H3d32907604691b4cu, &Ha63f9a49c2c1b10fu, &H0fcf80dc33721d53u, &Hd3c36113404ea4a8u,
		&H645a1cac083126e9u, &H3d70a3d70a3d70a3u, &Hccccccccccccccccu, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H4000000000000000u,
		&H5000000000000000u, &Ha400000000000000u, &H4d00000000000000u, &Hf020000000000000u, &H6c28000000000000u, &Hc732000000000000u, &H3c7f400000000000u, &H4b9f100000000000u,
		&H1e86d40000000000u, &H1314448000000000u, &H17d955a000000000u, &H5dcfab0800000000u, &H5aa1cae500000000u, &Hf14a3d9e40000000u, &H6d9ccd05d0000000u, &He4820023a2000000u,
		&Hdda2802c8a800000u, &Hd50b2037ad200000u, &H4526f422cc340000u, &H9670b12b7f410000u, &H3c0cdd765f114000u, &Ha5880a69fb6ac800u, &H8eea0d047a457a00u, &H72a4904598d6d880u,
		&H47a6da2b7f864750u, &H999090b65f67d924u, &Hfff4b4e3f741cf6du, &Hbff8f10e7a8921a4u, &Haff72d52192b6a0du, &H9bf4f8a69f764490u, &H02f236d04753d5b4u, &H01d762422c946590u,
		&H424d3ad2b7b97ef5u, &Hd2e0898765a7deb2u, &H63cc55f49f88eb2fu, &H3cbf6b71c76b25fbu, &H8bef464e3945ef7au, &H97758bf0e3cbb5acu, &H3d52eeed1cbea317u, &H4ca7aaa863ee4bddu,
		&H8fe8caa93e74ef6au, &Hb3e2fd538e122b44u, &H60dbbca87196b616u, &Hbc8955e946fe31cdu, &H6babab6398bdbe41u, &Hc696963c7eed2dd1u, &Hfc1e1de5cf543ca2u, &H3b25a55f43294bcbu,
		&H49ef0eb713f39ebeu, &H6e3569326c784337u, &H49c2c37f07965404u, &Hdc33745ec97be906u, &H69a028bb3ded71a3u, &Hc40832ea0d68ce0cu, &Hf50a3fa490c30190u, &H792667c6da79e0fau,
		&H577001b891185938u, &Hed4c0226b55e6f86u, &H544f8158315b05b4u, &H696361ae3db1c721u, &H03bc3a19cd1e38e9u, &H04ab48a04065c723u, &H62eb0d64283f9c76u, &H3ba5d0bd324f8394u,
		&Hca8f44ec7ee36479u, &H7e998b13cf4e1ecbu, &H9e3fedd8c321a67eu, &Hc5cfe94ef3ea101eu, &Hbba1f1d158724a12u, &H2a8a6e45ae8edc97u, &Hf52d09d71a3293bdu, &H593c2626705f9c56u,
		&H6f8b2fb00c77836cu, &H0b6dfb9c0f956447u, &H4724bd4189bd5eacu, &H58edec91ec2cb657u, &H2f2967b66737e3edu, &Hbd79e0d20082ee74u, &Hecd8590680a3aa11u, &He80e6f4820cc9495u,
		&H3109058d147fdcddu, &Hbd4b46f0599fd415u, &H6c9e18ac7007c91au, &H03e2cf6bc604ddb0u, &H84db8346b786151cu, &He612641865679a63u, &H4fcb7e8f3f60c07eu, &He3be5e330f38f09du,
		&H5cadf5bfd3072cc5u, &H73d9732fc7c8f7f6u, &H2867e7fddcdd9afau, &Hb281e1fd541501b8u, &H1f225a7ca91a4226u, &H3375788de9b06958u, &H0052d6b1641c83aeu, &Hc0678c5dbd23a49au,
		&Hf840b7ba963646e0u, &Hb650e5a93bc3d898u, &Ha3e51f138ab4cebeu, &Hc66f336c36b10137u, &Hb80b0047445d4184u, &Ha60dc059157491e5u, &H87c89837ad68db2fu, &H29babe4598c311fbu,
		&Hf4296dd6fef3d67au, &H1899e4a65f58660cu, &H5ec05dcff72e7f8fu, &H76707543f4fa1f73u, &H6a06494a791c53a8u, &H0487db9d17636892u, &H45a9d2845d3c42b6u, &H0b8a2392ba45a9b2u,
		&H8e6cac7768d7141eu, &H3207d795430cd926u, &H7f44e6bd49e807b8u, &H5f16206c9c6209a6u, &H36dba887c37a8c0fu, &Hc2494954da2c9789u, &Hf2db9baa10b7bd6cu, &H6f92829494e5acc7u,
		&Hcb772339ba1f17f9u, &Hff2a760414536efbu, &Hfef5138519684abau, &H7eb258665fc25d69u, &Hef2f773ffbd97a61u, &Haafb550ffacfd8fau, &H95ba2a53f983cf38u, &Hdd945a747bf26183u,
		&H94f971119aeef9e4u, &H7a37cd5601aab85du, &Hac62e055c10ab33au, &H577b986b314d6009u, &Hed5a7e85fda0b80bu, &H14588f13be847307u, &H596eb2d8ae258fc8u, &H6fca5f8ed9aef3bbu,
		&H25de7bb9480d5854u, &Haf561aa79a10ae6au, &H1b2ba1518094da04u, &H90fb44d2f05d0842u, &H353a1607ac744a53u, &H42889b8997915ce8u, &H69956135febada11u, &H43fab9837e699095u,
		&H94f967e45e03f4bbu, &H1d1be0eebac278f5u, &H6462d92a69731732u, &H7d7b8f7503cfdcfeu, &H5cda735244c3d43eu, &H3a0888136afa64a7u, &H088aaa1845b8fdd0u, &H8aad549e57273d45u,
		&H36ac54e2f678864bu, &H84576a1bb416a7ddu, &H656d44a2a11c51d5u, &H9f644ae5a4b1b325u, &H873d5d9f0dde1feeu, &Ha90cb506d155a7eau, &H09a7f12442d588f2u, &H0c11ed6d538aeb2fu,
		&H8f1668c8a86da5fau, &Hf96e017d694487bcu, &H37c981dcc395a9acu, &H85bbe253f47b1417u, &H93956d7478ccec8eu, &H387ac8d1970027b2u, &H06997b05fcc0319eu, &H441fece3bdf81f03u,
		&Hd527e81cad7626c3u, &H8a71e223d8d3b074u, &Hf6872d5667844e49u, &Hb428f8ac016561dbu, &He13336d701beba52u, &Hecc0024661173473u, &H27f002d7f95d0190u, &H31ec038df7b441f4u,
		&H7e67047175a15271u, &H0f0062c6e984d386u, &H52c07b78a3e60868u, &Ha7709a56ccdf8a82u, &H88a66076400bb691u, &H6acff893d00ea435u, &H0583f6b8c4124d43u, &Hc3727a337a8b704au,
		&H744f18c0592e4c5cu, &H1162def06f79df73u, &H8addcb5645ac2ba8u, &H6d953e2bd7173692u, &Hc8fa8db6ccdd0437u, &H1d9c9892400a22a2u, &H2503beb6d00cab4bu, &H2e44ae64840fd61du,
		&H5ceaecfed289e5d2u, &H7425a83e872c5f47u, &Hd12f124e28f77719u, &H82bd6b70d99aaa6fu, &H636cc64d1001550bu, &H3c47f7e05401aa4eu, &H65acfaec34810a71u, &H7f1839a741a14d0du,
		&H1ede48111209a050u, &H934aed0aab460432u, &Hf81da84d5617853fu, &H36251260ab9d668eu, &Hc1d72b7c6b426019u, &Hb24cf65b8612f81fu, &Hdee033f26797b627u, &H169840ef017da3b1u,
		&H8e1f289560ee864eu, &Hf1a6f2bab92a27e2u, &Hae10af696774b1dbu, &Hacca6da1e0a8ef29u, &H17fd090a58d32af3u, &Hddfc4b4cef07f5b0u, &H4abdaf101564f98eu, &H9d6d1ad41abe37f1u,
		&H84c86189216dc5edu, &H32fd3cf5b4e49bb4u, &H3fbc8c33221dc2a1u, &H0fabaf3feaa5334au, &H29cb4d87f2a7400eu, &H743e20e9ef511012u, &H914da9246b255416u, &H1ad089b6c2f7548eu,
		&Ha184ac2473b529b1u, &Hc9e5d72d90a2741eu, &H7e2fa67c7a658892u, &Hddbb901b98feeab7u, &H552a74227f3ea565u, &Hd53a88958f87275fu, &H8a892abaf368f137u, &H2d2b7569b0432d85u,
		&H9c3b29620e29fc73u, &H8349f3ba91b47b8fu, &H241c70a936219a73u, &Hed238cd383aa0110u, &Hf4363804324a40aau, &Hb143c6053edcd0d5u, &Hdd94b7868e94050au, &Hca7cf2b4191c8326u,
		&Hfd1c2f611f63a3f0u, &Hbc633b39673c8cecu, &Hd5be0503e085d813u, &H4b2d8644d8a74e18u, &Hddf8e7d60ed1219eu, &Hcabb90e5c942b503u, &H3d6a751f3b936243u, &H0cc512670a783ad4u,
		&H27fb2b80668b24c5u, &Hb1f9f660802dedf6u, &H5e7873f8a0396973u, &Hdb0b487b6423e1e8u, &H91ce1a9a3d2cda62u, &H7641a140cc7810fbu, &Ha9e904c87fcb0a9du, &H546345fa9fbdcd44u,
		&Ha97c177947ad4095u, &H49ed8eabcccc485du, &H5c68f256bfff5a74u, &H73832eec6fff3111u, &Hc831fd53c5ff7eabu, &Hba3e7ca8b77f5e55u, &H28ce1bd2e55f35ebu, &H7980d163cf5b81b3u,
		&Hd7e105bcc332621fu, &H8dd9472bf3fefaa7u, &Hb14f98f6f0feb951u, &H6ed1bf9a569f33d3u, &H0a862f80ec4700c8u, &Hcd27bb612758c0fau, &H8038d51cb897789cu, &He0470a63e6bd56c3u,
		&H1858ccfce06cac74u, &H0f37801e0c43ebc8u, &Hd30560258f54e6bau, &H47c6b82ef32a2069u, &H4cdc331d57fa5441u, &He0133fe4adf8e952u, &H58180fddd97723a6u, &H570f09eaa7ea7648u,
		&H2cd2cc6551e513dau, &Hf8077f7ea65e58d1u, &Hfb04afaf27faf782u, &H79c5db9af1f9b563u, &H18375281ae7822bcu, &H8f2293910d0b15b5u, &Hb2eb3875504ddb22u, &H5fa60692a46151ebu,
		&Hdbc7c41ba6bcd333u, &H12b9b522906c0800u, &Hd768226b34870a00u, &He6a1158300d46640u, &H60495ae3c1097fd0u, &H385bb19cb14bdfc4u, &H46729e03dd9ed7b5u, &H6c07a2c26a8346d1u,
		&Hc7098b7305241885u, &Hb8cbee4fc66d1ea7u, &H737f74f1dc043328u, &H505f522e53053ff2u, &H647726b9e7c68fefu, &H5eca783430dc19f5u, &Hb67d16413d132072u, &He41c5bd18c57e88fu,
		&H8e91b962f7b6f159u, &H723627bbb5a4adb0u, &Hcec3b1aaa30dd91cu, &H213a4f0aa5e8a7b1u, &Ha988e2cd4f62d19du, &H93eb1b80a33b8605u, &Hbc72f130660533c3u, &Heb8fad7c7f8680b4u,
		&Ha67398db9f6820e1u
	} as UInt64[const 649]

	const digit_offsets = {
		&H0333333333333333u, &H0000000000000000u, &Hf99999999999999au, &Hf000000000000000u,
		&Hefffffffffffffffu, &He666666666666667u, &He000000000000000u, &Hdccccccccccccccdu,
		&Hd333333333333333u, &Hd000000000000000u, &Hc99999999999999au, &Hc000000000000000u,
		&Hc000000000000000u, &Hb666666666666667u, &Hb000000000000000u, &Haccccccccccccccdu
	} as UInt64[const 16]

	const float_digit_offsets = {
		&H03333333u, &H00000000u, &Hf999999au, &Hf0000000u,
		&Hefffffffu, &He6666666u, &He0000000u, &Hdcccccccu,
		&Hd3333333u, &Hd0000000u, &Hc9999999u, &Hc0000000u,
		&Hc0000000u, &Hb6666666u, &Hb0000000u, &Hacccccccu
	} as UInt32[const 16]

	const digits2 = {
		&H3030u, &H3130u, &H3230u, &H3330u, &H3430u, &H3530u, &H3630u, &H3730u, &H3830u, &H3930u,
		&H3031u, &H3131u, &H3231u, &H3331u, &H3431u, &H3531u, &H3631u, &H3731u, &H3831u, &H3931u,
		&H3032u, &H3132u, &H3232u, &H3332u, &H3432u, &H3532u, &H3632u, &H3732u, &H3832u, &H3932u,
		&H3033u, &H3133u, &H3233u, &H3333u, &H3433u, &H3533u, &H3633u, &H3733u, &H3833u, &H3933u,
		&H3034u, &H3134u, &H3234u, &H3334u, &H3434u, &H3534u, &H3634u, &H3734u, &H3834u, &H3934u,
		&H3035u, &H3135u, &H3235u, &H3335u, &H3435u, &H3535u, &H3635u, &H3735u, &H3835u, &H3935u,
		&H3036u, &H3136u, &H3236u, &H3336u, &H3436u, &H3536u, &H3636u, &H3736u, &H3836u, &H3936u,
		&H3037u, &H3137u, &H3237u, &H3337u, &H3437u, &H3537u, &H3637u, &H3737u, &H3837u, &H3937u,
		&H3038u, &H3138u, &H3238u, &H3338u, &H3438u, &H3538u, &H3638u, &H3738u, &H3838u, &H3938u,
		&H3039u, &H3139u, &H3239u, &H3339u, &H3439u, &H3539u, &H3639u, &H3739u, &H3839u, &H3939u
	} as UInt16[const 100]

	const pow5_table = {
		1u, 5u, 25u, 125u, 625u, 3125u, 15625u,
		78125u, 390625u, 1953125u, 9765625u, 48828125u, 244140625u
	} as UInt32[const 13]

	const pow10_table = {
		1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u, 100000000u,
		1000000000u, 10000000000u, 100000000000u, 1000000000000u, 10000000000000u,
		100000000000000u, 1000000000000000u, 10000000000000000u,
		100000000000000000u, 1000000000000000000u
	} as UInt64[const 19]

	' Swizzle index vectors for inserting a '.' slot (0xff -> 0) at point_pos in 1..15
	const dot_swizzle = {
		&H0f0e0d0c0b0a09080706050403020100u,
		&H0e0d0c0b0a090807060504030201ff00u,
		&H0e0d0c0b0a0908070605040302ff0100u,
		&H0e0d0c0b0a09080706050403ff020100u,
		&H0e0d0c0b0a090807060504ff03020100u,
		&H0e0d0c0b0a0908070605ff0403020100u,
		&H0e0d0c0b0a09080706ff050403020100u,
		&H0e0d0c0b0a090807ff06050403020100u,
		&H0e0d0c0b0a0908ff0706050403020100u,
		&H0e0d0c0b0a09ff080706050403020100u,
		&H0e0d0c0b0aff09080706050403020100u,
		&H0e0d0c0bff0a09080706050403020100u,
		&H0e0d0cff0b0a09080706050403020100u,
		&H0e0dff0c0b0a09080706050403020100u,
		&H0eff0d0c0b0a09080706050403020100u,
		&Hff0e0d0c0b0a09080706050403020100u
	} as UInt128[const 16]

	const shift_swizzle = {
		&H000f0e0d0c0b0a090807060504030201u,
		&H0f0e0d0c0b0a09080706050403020100u
	} as UInt128[const 2]

	class ShortestDec
		var sig = 0u
		var exp = 0
		var last_digit = 0
		var has_last_digit = false

		function ShortestDec( )
		endfunction

		function ShortestDec( sig as UInt64, exp as Int64, last_digit as Int64, has_last_digit as Boolean )
			self.sig = sig
			self.exp = exp
			self.last_digit = last_digit
			self.has_last_digit = has_last_digit
		endfunction
	endclass

	class Bcd8
		var ascii = 0u
		var len = 0

		function Bcd8( )
		endfunction

		function Bcd8( ascii as UInt64, len as Int64 )
			self.ascii = ascii
			self.len = len
		endfunction
	endclass

	class ScaledValue
		var integral = 0u
		var fraction = 0u
		var fraction_tail = 0u

		function ScaledValue( )
		endfunction

		function ScaledValue( integral as UInt64, fraction as UInt64, fraction_tail as UInt64 )
			self.integral = integral
			self.fraction = fraction
			self.fraction_tail = fraction_tail
		endfunction
	endclass

	class Writer
		private var dst as Handle
		var pos = 0
		var cap = 0
		var count = 0

		unsafe function Writer( dst as Handle, cap as Int64 )
			self.dst = dst
			self.cap = cap
		endfunction

		unsafe function put_char( ch as Char8 )
			if pos < cap then
				std.sys.store( std.sys.offset( dst, pos ), ch )
				pos += 1
			endif
			count += 1
		endfunction

		unsafe function put_zeros( n as Int64 )
			if n <= 0 then
				return
			endif
			var i = 0
			while i < n and pos < cap
				std.sys.store( std.sys.offset( dst, pos ), 48 as Char8 )
				pos += 1
				i += 1
			wend
			count += n
		endfunction

		unsafe function put_digits_big( src as Char8[const 805], start as Int64, n as Int64 )
			if n <= 0 then
				return
			endif
			var i = 0
			while i < n and pos < cap
				std.sys.store( std.sys.offset( dst, pos ), src[start + i] )
				pos += 1
				i += 1
			wend
			count += n
		endfunction

		unsafe function put_exp( dec_exp as Int64 )
			put_char( 101 as Char8 )
			var abs_exp as Int64
			if dec_exp >= 0 then
				put_char( 43 as Char8 )
				abs_exp = dec_exp
			else
				put_char( 45 as Char8 )
				abs_exp = -dec_exp
			endif
			if abs_exp >= 100 then
				var hi = abs_exp / 100
				if hi >= 10 then
					put_char( ( 48 + hi / 10 ) as Char8 )
				endif
				put_char( ( 48 + hi % 10 ) as Char8 )
				abs_exp = abs_exp - hi * 100
			endif
			var pair = std.__zmij.digits2[abs_exp]
			put_char( UInt8.from_wrapped( pair ) as Char8 )
			put_char( UInt8.from_wrapped( pair >> 8 ) as Char8 )
		endfunction
	endclass

	function compute_dec_exp( bin_exp as Int64, regular as Boolean ) as Int64
		if regular then
			return ( bin_exp * 315653 ) >> 20
		endif
		return ( bin_exp * 315653 - 131072 ) >> 20
	endfunction

	function compute_exp_shift( bin_exp as Int64, dec_exp as Int64 ) as Int64
		var pow10_bin_exp = ( -dec_exp * 217707 ) >> 16
		return bin_exp + pow10_bin_exp + 1
	endfunction

	function umul192_hi128( x_hi as UInt64, x_lo as UInt64, y as UInt64 ) as UInt128
		return ( x_hi as UInt128 ) * ( y as UInt128 ) + ( ( ( x_lo as UInt128 ) * ( y as UInt128 ) ) >> 64 )
	endfunction

	class Bcd16
		var ascii as std.simd.UInt8x16
		var len = 0

		function Bcd16( )
		endfunction

		function Bcd16( ascii as std.simd.UInt8x16, len as Int64 )
			self.ascii = ascii
			self.len = len
		endfunction
	endclass

	' SIMD 16-digit BCD conversion: base 10**8 -> 4x10**4 -> 8x10**2 -> 16x10**1
	function to_digits16( value as UInt64 ) as std.__zmij.Bcd16
		var hi = value / 100000000u
		var lo = value - hi * 100000000u
		var hi_pair = hi.add_wrapped( &Hffffd8f0u.mul_wrapped( ( hi.mul_wrapped( 109951163u ) ) >> 40 ) )
		var lo_pair = lo.add_wrapped( &Hffffd8f0u.mul_wrapped( ( lo.mul_wrapped( 109951163u ) ) >> 40 ) )
		var y32 = std.bit_cast( std.simd.UInt32x4, std.simd.UInt64x2( lo_pair, hi_pair ) )
		var q100 = ( y32.mul_wrapped( 5243 as UInt32 ) ) >> 19
		var z16 = std.bit_cast( std.simd.UInt16x8, y32.add_wrapped( q100.mul_wrapped( 65436 as UInt32 ) ) )
		var q10 = ( z16.mul_wrapped( 103 as UInt16 ) ) >> 10
		var bcd = std.bit_cast( std.simd.UInt8x16, z16.add_wrapped( q10.mul_wrapped( 246 as UInt16 ) ) )
		var mask = std.simd.bits( bcd > std.simd.UInt8x16( 0 ) ) as UInt64
		var dig_len = 0
		if mask <> 0u then
			dig_len = 16 - ( mask.count_trailing_zeros( ) as Int64 )
		endif
		var ordered = std.simd.shuffle( bcd, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 )
		var ascii = ordered | std.simd.UInt8x16( 48 )
		return std.__zmij.Bcd16( ascii, dig_len )
	endfunction

	' SWAR 8-digit BCD conversion (Xiang JunBo): base 10000 -> 100 -> 10
	function to_bcd8( abcdefgh as UInt64 ) as std.__zmij.Bcd8
		var abcd_efgh = abcdefgh.add_wrapped( &Hffffd8f0u.mul_wrapped( ( abcdefgh.mul_wrapped( 109951163u ) ) >> 40 ) )
		var ab_cd_ef_gh = abcd_efgh.add_wrapped( &Hff9cu.mul_wrapped( ( ( abcd_efgh.mul_wrapped( 5243u ) ) >> 19 ) & &H7f0000007fu ) )
		var a_b_c_d_e_f_g_h = ab_cd_ef_gh.add_wrapped( &Hf6u.mul_wrapped( ( ( ab_cd_ef_gh.mul_wrapped( 103u ) ) >> 10 ) & &Hf000f000f000fu ) )
		var bcd = a_b_c_d_e_f_g_h.swap_bytes( )
		var len = ( 70 - ( ( bcd << 1 ) | 1u ).count_leading_zeros( ) as Int64 ) / 8
		return std.__zmij.Bcd8( bcd | &H3030303030303030u, len )
	endfunction

	' Writes 'e', sign, and 2-3 exponent digits to dst; returns bytes written
	unsafe function write_exp_raw( dst as Handle, dec_exp as Int64 ) as Int64
		var abs_exp = std.simd.select( dec_exp < 0, -dec_exp, dec_exp )
		var sign = std.simd.select( dec_exp < 0, 45 as UInt16, 43 as UInt16 )
		std.sys.store( dst, ( sign << 8 ) | ( 101 as UInt16 ) )
		var hi = ( abs_exp * 5243 ) >> 19
		std.sys.store( std.sys.offset( dst, 2 ), ( 48 + hi ) as Char8 )
		var pos = 2 + std.simd.select( abs_exp >= 100, 1, 0 )
		std.sys.store( std.sys.offset( dst, pos ), std.__zmij.digits2[abs_exp - hi * 100] )
		return pos + 2
	endfunction

	' Fast shortest-decimal conversion for Float64 (xjb 10**(-k-1) scaling)
	function to_decimal_double( bin_sig as UInt64, raw_exp as Int64, regular as Boolean ) as std.__zmij.ShortestDec
		var bin_exp = raw_exp - 1075
		if not regular then
			var dec_exp = std.__zmij.compute_dec_exp( bin_exp, false )
			var exp_shift = std.__zmij.compute_exp_shift( bin_exp, dec_exp + 1 )
			var idx = -dec_exp - 1 + 307
			var p_hi = std.__zmij.pow10_hi[idx]
			var p_lo = std.__zmij.pow10_lo[idx]
			var frac_shift = exp_shift + 52
			var fractional = ( p_hi << frac_shift ) | ( p_lo >> ( 64 - frac_shift ) )
			var half_ulp = p_hi >> ( 1 - exp_shift )
			var integral = half_ulp >> 11
			var round_up = half_ulp > ( UInt64.Max - fractional )
			var round_down = ( half_ulp >> 1 ) > fractional
			integral += std.simd.select( round_up, 1u, 0u )
			var digit = ( ( ( fractional as UInt128 ) * 10u + ( ( 1u << 63 ) - 1u ) as UInt128 ) >> 64 ) as Int64
			var lo = ( ( ( fractional.sub_wrapped( half_ulp >> 1 ) as UInt128 ) * 10u ) >> 64 ) as Int64 + 1
			if digit < lo then
				digit = lo
			endif
			return std.__zmij.ShortestDec( integral, dec_exp, digit, not round_up and not round_down )
		endif

		var dec_exp = ( bin_exp * 315653 ) >> 20
		var shift = std.__zmij.compute_exp_shift( bin_exp, dec_exp + 1 ) + 9
		var idx = -dec_exp - 1 + 307
		var p_hi = std.__zmij.pow10_hi[idx]
		var p_lo = std.__zmij.pow10_lo[idx]
		var prod = std.__zmij.umul192_hi128( p_hi, p_lo, bin_sig.shl_wrapped( shift ) )
		var prod_hi = ( prod >> 64 ) as UInt64
		var prod_lo = UInt64.from_wrapped( prod )

		var integral = prod_hi >> 9
		var fractional = ( prod_hi << 55 ) | ( prod_lo >> 9 )
		var even = 1u - ( bin_sig & 1u )
		var half_ulp = p_hi.shr_wrapped( 10 - shift ) + even
		var round_up = fractional.add_wrapped( half_ulp ) < fractional
		var round_down = half_ulp > fractional
		integral += std.simd.select( round_up, 1u, 0u )
		var offset = std.__zmij.digit_offsets[( ( prod_hi >> 5 ) & 15u ) as Int64]
		var digit = ( fractional.add_wrapped( offset ) >> 60 ) as Int64
		return std.__zmij.ShortestDec( integral, dec_exp, digit, not round_up and not round_down )
	endfunction

	' Fast shortest-decimal conversion for Float32 (64-bit multiply path)
	function to_decimal_float( bin_sig as UInt64, raw_exp as Int64, regular as Boolean ) as std.__zmij.ShortestDec
		var bin_exp = raw_exp - 150
		if not regular then
			var dec_exp = std.__zmij.compute_dec_exp( bin_exp, false )
			var exp_shift = std.__zmij.compute_exp_shift( bin_exp, dec_exp + 1 )
			var p_hi = std.__zmij.pow10_hi[-dec_exp - 1 + 307]
			var fractional = p_hi << ( exp_shift + 23 )
			var half_ulp = p_hi >> ( 1 - exp_shift )
			var integral = half_ulp >> 40
			var round_up = half_ulp > ( UInt64.Max - fractional )
			var round_down = ( half_ulp >> 1 ) > fractional
			integral += std.simd.select( round_up, 1u, 0u )
			var digit = ( ( ( fractional as UInt128 ) * 10u + ( ( 1u << 63 ) - 1u ) as UInt128 ) >> 64 ) as Int64
			var lo = ( ( ( fractional.sub_wrapped( half_ulp >> 1 ) as UInt128 ) * 10u ) >> 64 ) as Int64 + 1
			if digit < lo then
				digit = lo
			endif
			return std.__zmij.ShortestDec( integral, dec_exp, digit, not round_up and not round_down )
		endif

		var dec_exp = ( bin_exp * 315653 ) >> 20
		var shift = std.__zmij.compute_exp_shift( bin_exp, dec_exp + 1 ) + 32
		var p_hi = std.__zmij.pow10_hi[-dec_exp - 1 + 307]
		var prod = ( ( ( p_hi as UInt128 ) * ( bin_sig.shl_wrapped( shift ) as UInt128 ) ) >> 64 ) as UInt64

		var integral = prod >> 32
		var fractional = UInt32.from_wrapped( prod )
		var even = 1u - ( bin_sig & 1u )
		var half_ulp = UInt32.from_wrapped( p_hi.shr_wrapped( 65 - shift ) + even )
		var round_up = fractional.add_wrapped( half_ulp ) < fractional
		var round_down = half_ulp > fractional
		integral += std.simd.select( round_up, 1u, 0u )
		var offset = std.__zmij.float_digit_offsets[( fractional >> 28 ) as Int64]
		var digit = ( fractional.add_wrapped( offset ) >> 28 ) as Int64
		return std.__zmij.ShortestDec( integral, dec_exp, digit, not round_up and not round_down )
	endfunction

	unsafe function store16( dst as Handle, v as std.simd.UInt8x16 )
		std.sys.store( dst, v )
	endfunction

	' Writes 16-17 ASCII digits (raw unshifted UInt8x16 + last_ch) into dst (capacity >= 32), returning bytes written
	unsafe function format_double_digits( dst as Handle, raw_vec as std.simd.UInt8x16, last_ch as Char8, num_digits as Int64, dec_exp as Int64, extra as Int64, force_sci as Boolean ) as Int64
		var fixed = not force_sci and UInt64.from_wrapped( dec_exp + 4 ) < UInt64.from_wrapped( 20 + std.simd.select( num_digits > 16, 1, 0 ) )
		if fixed then
			var d_vec = std.simd.swizzle( raw_vec, std.bit_cast( std.simd.UInt8x16, std.__zmij.shift_swizzle[extra] ) )
			if dec_exp < 0 then
				std.sys.store( dst, &H3030303030303030u )
				std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
				var start = 1 - dec_exp
				std.__zmij.store16( std.sys.offset( dst, start ), d_vec )
				std.sys.store( std.sys.offset( dst, start + 15 + extra ), last_ch )
				return start + num_digits
			endif
			var point_pos = dec_exp + 1
			if num_digits <= point_pos then
				std.__zmij.store16( dst, d_vec )
				std.sys.store( std.sys.offset( dst, 15 + extra ), last_ch )
				return point_pos
			endif
			' Insert '.' slot via swizzle in one instruction (point_pos is in 1..15)
			if point_pos < 16 then
				var dotted = std.simd.swizzle( d_vec, std.bit_cast( std.simd.UInt8x16, std.__zmij.dot_swizzle[point_pos] ) )
				std.__zmij.store16( dst, dotted )
				std.sys.store( std.sys.offset( dst, 16 ), d_vec[15] as Char8 )
				std.sys.store( std.sys.offset( dst, 16 + extra ), last_ch )
			else
				std.__zmij.store16( dst, d_vec )
				std.sys.store( std.sys.offset( dst, 17 ), last_ch )
			endif
			std.sys.store( std.sys.offset( dst, point_pos ), 46 as Char8 )
			return num_digits + 1
		endif

		' Scientific: store raw_vec at dst + extra so first digit always lands at dst[1]
		var dst_dig = std.sys.offset( dst, extra )
		std.__zmij.store16( dst_dig, raw_vec )
		std.sys.store( std.sys.offset( dst_dig, 16 ), last_ch )
		var lead_ch = std.simd.select( extra = 0, raw_vec[1], raw_vec[0] ) as Char8
		std.sys.store( dst, lead_ch )
		std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
		var exp_pos = num_digits + std.simd.select( num_digits > 1, 1, 0 )
		return exp_pos + std.__zmij.write_exp_raw( std.sys.offset( dst, exp_pos ), dec_exp )
	endfunction

	' Writes 8-9 ASCII digits (d64 + last_ch) into dst (capacity >= 20), returning bytes written
	unsafe function format_float_digits( dst as Handle, d64 as UInt64, last_ch as Char8, num_digits as Int64, dec_exp as Int64, extra as Int64, force_sci as Boolean ) as Int64
		var max_exp = std.simd.select( num_digits > 7, num_digits, 7 )
		var fixed = not force_sci and UInt64.from_wrapped( dec_exp + 4 ) < UInt64.from_wrapped( max_exp + 4 )
		if fixed then
			if dec_exp < 0 then
				std.sys.store( dst, &H3030303030303030u )
				std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
				var start = 1 - dec_exp
				std.sys.store( std.sys.offset( dst, start ), d64 )
				std.sys.store( std.sys.offset( dst, start + 7 + extra ), last_ch )
				return start + num_digits
			endif
			var point_pos = dec_exp + 1
			if num_digits <= point_pos then
				std.sys.store( dst, d64 )
				std.sys.store( std.sys.offset( dst, 7 + extra ), last_ch )
				return point_pos
			endif
			std.sys.store( dst, d64 )
			if point_pos < 8 then
				std.sys.store( std.sys.offset( dst, point_pos + 1 ), d64 >> ( point_pos * 8 ) )
			endif
			std.sys.store( std.sys.offset( dst, 8 + extra ), last_ch )
			std.sys.store( std.sys.offset( dst, point_pos ), 46 as Char8 )
			return num_digits + 1
		endif

		' Scientific: d[.ddd]e±EE
		std.sys.store( std.sys.offset( dst, 1 ), d64 )
		std.sys.store( std.sys.offset( dst, 8 + extra ), last_ch )
		std.sys.store( dst, UInt8.from_wrapped( d64 ) as Char8 )
		std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
		var exp_pos = num_digits + std.simd.select( num_digits > 1, 1, 0 )
		return exp_pos + std.__zmij.write_exp_raw( std.sys.offset( dst, exp_pos ), dec_exp )
	endfunction

	unsafe function write_double_shortest_raw( dst as Handle, value as Float64, force_sci as Boolean ) as Int64
		var bits = std.bit_cast( UInt64, value )
		var raw_exp = ( ( bits >> 52 ) & &H7ffu ) as Int64
		var bin_sig = bits & &Hfffffffffffffu
		var neg_int = ( bits >> 63 ) as Int64
		if raw_exp = 2047 then
			if bin_sig <> 0u then
				std.sys.store( dst, &H006e616eu as UInt32 )
				return 3
			endif
			std.sys.store( dst, 45 as Char8 )
			std.sys.store( std.sys.offset( dst, neg_int ), &H00666e69u as UInt32 )
			return neg_int + 3
		endif

		std.sys.store( dst, 45 as Char8 )
		var pos = neg_int
		var start = std.sys.offset( dst, pos )
		if raw_exp = 0 and bin_sig = 0u then
			std.sys.store( start, 48 as Char8 )
			if force_sci then
				return pos + 1 + std.__zmij.write_exp_raw( std.sys.offset( start, 1 ), 0 )
			endif
			return pos + 1
		endif

		var dec as std.__zmij.ShortestDec
		if raw_exp = 0 then
			dec = std.optimization.noinline( std.__zmij.to_decimal_double( bin_sig, 1, true ) )
			var lz = ( dec.sig | 1u ).count_leading_zeros( ) as Int64
			var nd = ( ( 63 - lz ) * 315653 ) >> 20
			if dec.sig <> 0u then
				nd += 1
			endif
			if dec.sig >= std.__zmij.pow10_table[nd] then
				nd += 1
			endif
			var num_zeros = 14 - nd
			if num_zeros >= 0 then
				var ld = 0u
				if dec.has_last_digit then
					ld = dec.last_digit as UInt64
				endif
				var dec_sig = dec.sig * 10u + ld
				dec = std.__zmij.ShortestDec( dec_sig * std.__zmij.pow10_table[num_zeros], dec.exp - num_zeros - 1, 0, false )
			endif
		else
			dec = std.optimization.inline( std.__zmij.to_decimal_double( bin_sig | ( 1u << 52 ), raw_exp, bin_sig <> 0u ) )
		endif

		var extra = 0
		if dec.sig >= 1000000000000000u then
			extra = 1
		endif
		var dec_exp = dec.exp + 15 + extra

		var dig = std.__zmij.to_digits16( dec.sig )
		var num_digits = std.simd.select( dec.has_last_digit, 16 + extra, dig.len - ( 1 - extra ) )
		var last_ch = ( 48 + std.simd.select( dec.has_last_digit, dec.last_digit, 0 ) ) as Char8

		return pos + std.__zmij.format_double_digits( start, dig.ascii, last_ch, num_digits, dec_exp, extra, force_sci )
	endfunction

	unsafe function write_float_shortest_raw( dst as Handle, value as Float32, force_sci as Boolean ) as Int64
		var bits = std.bit_cast( UInt32, value ) as UInt64
		var raw_exp = ( ( bits >> 23 ) & &Hffu ) as Int64
		var bin_sig = bits & &H7fffffu
		var neg_int = ( bits >> 31 ) as Int64
		if raw_exp = 255 then
			if bin_sig <> 0u then
				std.sys.store( dst, &H006e616eu as UInt32 )
				return 3
			endif
			std.sys.store( dst, 45 as Char8 )
			std.sys.store( std.sys.offset( dst, neg_int ), &H00666e69u as UInt32 )
			return neg_int + 3
		endif

		std.sys.store( dst, 45 as Char8 )
		var pos = neg_int
		var start = std.sys.offset( dst, pos )
		if raw_exp = 0 and bin_sig = 0u then
			std.sys.store( start, 48 as Char8 )
			if force_sci then
				return pos + 1 + std.__zmij.write_exp_raw( std.sys.offset( start, 1 ), 0 )
			endif
			return pos + 1
		endif

		var dec as std.__zmij.ShortestDec
		if raw_exp = 0 then
			dec = std.optimization.noinline( std.__zmij.to_decimal_float( bin_sig, 1, true ) )
			var lz = ( dec.sig | 1u ).count_leading_zeros( ) as Int64
			var nd = ( ( 63 - lz ) * 315653 ) >> 20
			if dec.sig <> 0u then
				nd += 1
			endif
			if dec.sig >= std.__zmij.pow10_table[nd] then
				nd += 1
			endif
			var num_zeros = 6 - nd
			if num_zeros >= 0 then
				var ld = 0u
				if dec.has_last_digit then
					ld = dec.last_digit as UInt64
				endif
				var dec_sig = dec.sig * 10u + ld
				dec = std.__zmij.ShortestDec( dec_sig * std.__zmij.pow10_table[num_zeros], dec.exp - num_zeros - 1, 0, false )
			endif
		else
			dec = std.optimization.inline( std.__zmij.to_decimal_float( bin_sig | ( 1u << 23 ), raw_exp, bin_sig <> 0u ) )
		endif

		var extra = 0
		if dec.sig >= 10000000u then
			extra = 1
		endif
		var dec_exp = dec.exp + 7 + extra
		if dec.sig < 1000000u then
			var ld = 0u
			if dec.has_last_digit then
				ld = dec.last_digit as UInt64
			endif
			dec.sig = 10u * dec.sig + ld
			dec.has_last_digit = false
			dec_exp -= 1
		endif

		var dig = std.__zmij.to_bcd8( dec.sig )
		var d64 = std.simd.select( extra = 0, ( dig.ascii >> 8 ) | ( 48u << 56 ), dig.ascii )
		var num_digits = std.simd.select( dec.has_last_digit, 8 + extra, dig.len - ( 1 - extra ) )
		var last_ch = ( 48 + std.simd.select( dec.has_last_digit, dec.last_digit, 0 ) ) as Char8

		return pos + std.__zmij.format_float_digits( start, d64, last_ch, num_digits, dec_exp, extra, force_sci )
	endfunction

	function scale( bin_sig as UInt64, bin_exp as Int64, dec_exp as Int64, digits_bits as Int64 ) as std.__zmij.ScaledValue
		var shift = 64 - digits_bits
		var point_shift = shift - std.__zmij.compute_exp_shift( bin_exp, dec_exp )
		var idx = -dec_exp + 307
		var p_hi = std.__zmij.pow10_hi[idx]
		var p_lo = std.__zmij.pow10_lo[idx]
		var p = std.__zmij.umul192_hi128( p_hi, p_lo.add_wrapped( 1u ), bin_sig << shift )
		var prod_hi = ( p >> 64 ) as UInt64
		var prod_lo = UInt64.from_wrapped( p )
		return std.__zmij.ScaledValue( prod_hi >> point_shift, prod_hi << ( 64 - point_shift ), prod_lo )
	endfunction

	function round_even( value as std.__zmij.ScaledValue ) as UInt64
		var tie_up = ( value.integral & 1u ) | std.simd.select( value.fraction_tail <> 0u, 1u, 0u )
		var half_minus_1 = ( 1u << 63 ) - 1u
		var sum = value.fraction.add_wrapped( half_minus_1 + tie_up )
		return value.integral + std.simd.select( sum < value.fraction, 1u, 0u )
	endfunction

	' Fast scientific notation for 0 <= precision <= 17 into dst (capacity >= 32)
	unsafe function write_scientific_raw( dst as Handle, bin_sig as UInt64, bin_exp as Int64, num_sig_bits as Int64, digits_bits as Int64, precision as Int64 ) as Int64
		var sig_digits = precision + 1
		var dec_exp = std.__zmij.compute_dec_exp( bin_exp + num_sig_bits, true ) - ( sig_digits - 1 )
		var scaled = std.__zmij.scale( bin_sig, bin_exp, dec_exp, digits_bits )
		var dec_sig = std.__zmij.round_even( scaled )
		if dec_sig >= std.__zmij.pow10_table[sig_digits] then
			dec_sig = scaled.integral / 10u
			var last_digit = scaled.integral - dec_sig * 10u
			var tie_up = ( dec_sig & 1u ) | std.simd.select( ( scaled.fraction | scaled.fraction_tail ) <> 0u, 1u, 0u )
			dec_sig += std.simd.select( last_digit + tie_up > 5u, 1u, 0u )
			dec_exp += 1
		endif
		var lead_exp = dec_exp + sig_digits - 1
		var padded = dec_sig * std.__zmij.pow10_table[18 - sig_digits]
		var top16 = padded / 100u
		var lo2 = ( padded - top16 * 100u ) as Int64
		var d_vec = std.__zmij.to_digits16( top16 ).ascii
		std.__zmij.store16( std.sys.offset( dst, 1 ), d_vec )
		std.sys.store( std.sys.offset( dst, 17 ), std.__zmij.digits2[lo2] )
		std.sys.store( dst, d_vec[0] as Char8 )
		std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
		var exp_pos = sig_digits + std.simd.select( sig_digits > 1, 1, 0 )
		return exp_pos + std.__zmij.write_exp_raw( std.sys.offset( dst, exp_pos ), lead_exp )
	endfunction

	' Fast fixed notation for 0 <= precision <= 18 into dst (capacity >= 32 + precision)
	' Returns -1 if num_digits > 18 (caller falls back to BigInt)
	unsafe function write_fixed_raw( dst as Handle, bin_sig as UInt64, bin_exp as Int64, num_sig_bits as Int64, digits_bits as Int64, precision as Int64 ) as Int64
		var dec_exp = std.__zmij.compute_dec_exp( bin_exp + num_sig_bits, true ) - 17
		var scaled = std.__zmij.scale( bin_sig, bin_exp, dec_exp, digits_bits )
		var integral = scaled.integral
		var has_fraction = ( scaled.fraction | scaled.fraction_tail ) <> 0u
		var num_scaled_digits = 18 + std.simd.select( integral >= std.__zmij.pow10_table[18], 1, 0 )
		var lead_exp = dec_exp + num_scaled_digits - 1
		var num_digits = lead_exp + 1 + precision

		if num_digits <= 0 then
			var half = 5u * std.__zmij.pow10_table[17]
			var round_up = num_scaled_digits = 18 and lead_exp = -precision - 1 and ( integral + std.simd.select( has_fraction, 1u, 0u ) > half )
			var last_ch = ( 48 + std.simd.select( round_up, 1, 0 ) ) as Char8
			if precision = 0 then
				std.sys.store( dst, last_ch )
				return 1
			endif
			std.sys.store( dst, &H2e30u as UInt16 )
			var z = 0
			while z < precision - 1
				std.sys.store( std.sys.offset( dst, 2 + z ), 48 as Char8 )
				z += 1
			wend
			std.sys.store( std.sys.offset( dst, 1 + precision ), last_ch )
			return 2 + precision
		endif

		if num_digits > 18 then
			return -1
		endif

		var dec_sig = 0u
		if num_digits < num_scaled_digits then
			var pow = std.__zmij.pow10_table[num_scaled_digits - num_digits]
			dec_sig = integral / pow
			var remainder = integral - dec_sig * pow
			var half = pow / 2u
			var tie_up = ( dec_sig & 1u ) | std.simd.select( has_fraction, 1u, 0u )
			dec_sig += std.simd.select( remainder + tie_up > half, 1u, 0u )
		else
			dec_sig = std.__zmij.round_even( scaled )
		endif
		if dec_sig >= std.__zmij.pow10_table[num_digits] then
			lead_exp += 1
			dec_sig = dec_sig / 10u
		endif

		var padded = dec_sig * std.__zmij.pow10_table[18 - num_digits]
		var top16 = padded / 100u
		var lo2 = ( padded - top16 * 100u ) as Int64
		var d_vec = std.__zmij.to_digits16( top16 ).ascii

		var num_int_digits = lead_exp + 1
		var total = num_int_digits + precision

		if num_int_digits <= 0 then
			std.sys.store( dst, &H2e30u as UInt16 )
			var lead_zeros = -num_int_digits
			var z = 0
			while z < lead_zeros
				std.sys.store( std.sys.offset( dst, 2 + z ), 48 as Char8 )
				z += 1
			wend
			var d_start = 2 + lead_zeros
			std.__zmij.store16( std.sys.offset( dst, d_start ), d_vec )
			std.sys.store( std.sys.offset( dst, d_start + 16 ), std.__zmij.digits2[lo2] )
			return d_start + total
		endif

		if precision = 0 then
			std.__zmij.store16( dst, d_vec )
			std.sys.store( std.sys.offset( dst, 16 ), std.__zmij.digits2[lo2] )
			std.sys.store( std.sys.offset( dst, 18 ), 48 as Char8 )
			return total
		endif

		' Write integer part, '.', then fractional part (total <= 19)
		if num_int_digits < 16 then
			var dotted = std.simd.swizzle( d_vec, std.bit_cast( std.simd.UInt8x16, std.__zmij.dot_swizzle[num_int_digits] ) )
			std.__zmij.store16( dst, dotted )
			std.sys.store( std.sys.offset( dst, 16 ), d_vec[15] as Char8 )
			std.sys.store( std.sys.offset( dst, 17 ), std.__zmij.digits2[lo2] )
			std.sys.store( std.sys.offset( dst, 19 ), 48 as Char8 )
		else
			std.__zmij.store16( dst, d_vec )
			std.sys.store( std.sys.offset( dst, 16 ), std.__zmij.digits2[lo2] )
			if num_int_digits = 16 then
				std.sys.store( std.sys.offset( dst, 17 ), std.__zmij.digits2[lo2] )
				std.sys.store( std.sys.offset( dst, 19 ), 48 as Char8 )
			elseif num_int_digits = 17 then
				std.sys.store( std.sys.offset( dst, 18 ), UInt8.from_wrapped( std.__zmij.digits2[lo2] >> 8 ) as Char8 )
				std.sys.store( std.sys.offset( dst, 19 ), 48 as Char8 )
			else
				std.sys.store( std.sys.offset( dst, 19 ), 48 as Char8 )
			endif
		endif
		std.sys.store( std.sys.offset( dst, num_int_digits ), 46 as Char8 )
		return total + 1
	endfunction

	' Fast general notation for 1 <= precision <= 18 into dst (capacity >= 32)
	unsafe function write_general_raw( dst as Handle, bin_sig as UInt64, bin_exp as Int64, num_sig_bits as Int64, digits_bits as Int64, precision as Int64 ) as Int64
		var dec_exp = std.__zmij.compute_dec_exp( bin_exp + num_sig_bits, true ) - ( precision - 1 )
		var scaled = std.__zmij.scale( bin_sig, bin_exp, dec_exp, digits_bits )
		var dec_sig = std.__zmij.round_even( scaled )
		if dec_sig >= std.__zmij.pow10_table[precision] then
			dec_sig = scaled.integral / 10u
			var last_digit = scaled.integral - dec_sig * 10u
			var tie_up = ( dec_sig & 1u ) | std.simd.select( ( scaled.fraction | scaled.fraction_tail ) <> 0u, 1u, 0u )
			dec_sig += std.simd.select( last_digit + tie_up > 5u, 1u, 0u )
			dec_exp += 1
		endif
		var lead_exp = dec_exp + precision - 1
		var padded = dec_sig * std.__zmij.pow10_table[18 - precision]
		var top16 = padded / 100u
		var lo2 = ( padded - top16 * 100u ) as Int64
		var dig = std.__zmij.to_digits16( top16 )
		var num_digits = dig.len
		if lo2 <> 0 then
			num_digits = 18 - std.simd.select( lo2 % 10 = 0, 1, 0 )
		endif

		if UInt64.from_wrapped( lead_exp + 4 ) >= UInt64.from_wrapped( precision + 4 ) then
			std.__zmij.store16( std.sys.offset( dst, 1 ), dig.ascii )
			std.sys.store( std.sys.offset( dst, 17 ), std.__zmij.digits2[lo2] )
			std.sys.store( dst, dig.ascii[0] as Char8 )
			std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
			var exp_pos = num_digits + std.simd.select( num_digits > 1, 1, 0 )
			return exp_pos + std.__zmij.write_exp_raw( std.sys.offset( dst, exp_pos ), lead_exp )
		endif

		if lead_exp < 0 then
			std.sys.store( dst, &H3030303030303030u )
			std.sys.store( std.sys.offset( dst, 1 ), 46 as Char8 )
			var start = 1 - lead_exp
			std.__zmij.store16( std.sys.offset( dst, start ), dig.ascii )
			std.sys.store( std.sys.offset( dst, start + 16 ), std.__zmij.digits2[lo2] )
			return start + num_digits
		endif

		var point_pos = lead_exp + 1
		if point_pos >= num_digits then
			std.__zmij.store16( dst, dig.ascii )
			std.sys.store( std.sys.offset( dst, 16 ), std.__zmij.digits2[lo2] )
			return point_pos
		endif
		if point_pos < 16 then
			var dotted = std.simd.swizzle( dig.ascii, std.bit_cast( std.simd.UInt8x16, std.__zmij.dot_swizzle[point_pos] ) )
			std.__zmij.store16( dst, dotted )
			std.sys.store( std.sys.offset( dst, 16 ), dig.ascii[15] as Char8 )
			std.sys.store( std.sys.offset( dst, 17 ), std.__zmij.digits2[lo2] )
		elseif point_pos = 16 then
			std.__zmij.store16( dst, dig.ascii )
			std.sys.store( std.sys.offset( dst, 17 ), std.__zmij.digits2[lo2] )
		else
			std.__zmij.store16( dst, dig.ascii )
			var pair = std.__zmij.digits2[lo2]
			std.sys.store( std.sys.offset( dst, 16 ), UInt8.from_wrapped( pair ) as Char8 )
			std.sys.store( std.sys.offset( dst, 18 ), UInt8.from_wrapped( pair >> 8 ) as Char8 )
		endif
		std.sys.store( std.sys.offset( dst, point_pos ), 46 as Char8 )
		return num_digits + 1
	endfunction

	unsafe function write_number_big( w as std.__zmij.Writer mutable, digits as Char8[const 805], first as Int64, num_digits as Int64, lead_exp as Int64, fixed as Boolean, decimal_places as Int64, num_tail_zeros as Int64 )
		if not fixed then
			w.put_char( digits[first] )
			if num_digits - 1 + num_tail_zeros > 0 then
				w.put_char( 46 as Char8 )
				w.put_digits_big( digits, first + 1, num_digits - 1 )
				w.put_zeros( num_tail_zeros )
			endif
			w.put_exp( lead_exp )
			return
		endif

		var point_pos = lead_exp + 1
		var num_int_digits = 0
		if point_pos <= 0 then
			w.put_char( 48 as Char8 )
		else
			if point_pos < num_digits then
				num_int_digits = point_pos
			else
				num_int_digits = num_digits
			endif
			w.put_digits_big( digits, first, num_int_digits )
			w.put_zeros( point_pos - num_int_digits )
		endif
		if decimal_places <= 0 then
			return
		endif
		w.put_char( 46 as Char8 )
		var num_lead_zeros = 0
		if point_pos < 0 then
			num_lead_zeros = -point_pos
		endif
		w.put_zeros( num_lead_zeros )
		var num_frac_digits = num_digits - num_int_digits
		w.put_digits_big( digits, first + num_int_digits, num_frac_digits )
		w.put_zeros( decimal_places - num_lead_zeros - num_frac_digits )
	endfunction

	' Minimal binary big integer (little-endian base-2**32 limbs) for exact
	' rounding in fixed/scientific formats with large precision or large fixed values
	class BigInt
		var limbs as UInt32[const 84]
		var num_limbs = 0

		function BigInt( value as UInt64 )
			limbs[0] = UInt32.from_wrapped( value )
			limbs[1] = UInt32.from_wrapped( value >> 32 )
			num_limbs = 2
			trim( )
		endfunction

		function trim( )
			while num_limbs > 0 and limbs[num_limbs - 1] = ( 0 as UInt32 )
				num_limbs -= 1
			wend
		endfunction

		function shl( n as Int64 )
			if num_limbs = 0 or n = 0 then
				return
			endif
			var limb_shift = n >> 5
			var bit_shift = n & 31
			if bit_shift = 0 then
				var i = num_limbs - 1
				while i >= 0
					limbs[i + limb_shift] = limbs[i]
					i -= 1
				wend
				num_limbs += limb_shift
			else
				limbs[num_limbs + limb_shift] = limbs[num_limbs - 1] >> ( 32 - bit_shift )
				var i = num_limbs - 1
				while i > 0
					limbs[i + limb_shift] = ( limbs[i] << bit_shift ) | ( limbs[i - 1] >> ( 32 - bit_shift ) )
					i -= 1
				wend
				limbs[limb_shift] = limbs[0] << bit_shift
				num_limbs += limb_shift + 1
			endif
			var z = 0
			while z < limb_shift
				limbs[z] = 0 as UInt32
				z += 1
			wend
			trim( )
		endfunction

		function divmod_1e9( ) as UInt32
			var remainder = 0u
			var i = num_limbs - 1
			while i >= 0
				var div = ( remainder << 32 ) | ( limbs[i] as UInt64 )
				limbs[i] = UInt32.from_wrapped( div / 1000000000u )
				remainder = div % 1000000000u
				i -= 1
			wend
			trim( )
			return UInt32.from_wrapped( remainder )
		endfunction

		function mul( factor as UInt32 )
			var carry = 0u
			var i = 0
			while i < num_limbs
				var product = ( limbs[i] as UInt64 ) * ( factor as UInt64 ) + carry
				limbs[i] = UInt32.from_wrapped( product )
				carry = product >> 32
				i += 1
			wend
			if carry <> 0u then
				limbs[num_limbs] = UInt32.from_wrapped( carry )
				num_limbs += 1
			endif
		endfunction

		function mul_pow5( n as Int64 )
			var left = n
			while left >= 13
				mul( 1220703125 as UInt32 )
				left -= 13
			wend
			if left <> 0 then
				mul( std.__zmij.pow5_table[left] )
			endif
		endfunction
	endclass

	function any_nonzero_big( digits as Char8[const 805], first as Int64, last as Int64 ) as Boolean
		var i = first
		while i < last
			if digits[i] <> 48 as Char8 then
				return true
			endif
			i += 1
		wend
		return false
	endfunction

	' fmt_kind: 0 = general, 1 = fixed, 2 = scientific
	unsafe function write_big_core( w as std.__zmij.Writer mutable, bin_sig as UInt64, bin_exp as Int64, precision as Int64, fmt_kind as Int64 )
		var general = fmt_kind = 0
		var fixed = fmt_kind = 1
		var digits as Char8[const 805]
		var num = std.__zmij.BigInt( bin_sig )
		var base_exp = 0
		if bin_exp >= 0 then
			num.shl( bin_exp )
		else
			num.mul_pow5( -bin_exp )
			base_exp = bin_exp
		endif

		var first = 805
		var group = num.divmod_1e9( )
		while num.num_limbs <> 0
			var k = 0
			while k < 9
				first -= 1
				digits[first] = ( 48 as UInt32 + group % ( 10 as UInt32 ) ) as Char8
				group = group / ( 10 as UInt32 )
				k += 1
			wend
			group = num.divmod_1e9( )
		wend
		repeat
			first -= 1
			digits[first] = ( 48 as UInt32 + group % ( 10 as UInt32 ) ) as Char8
			group = group / ( 10 as UInt32 )
		until group = ( 0 as UInt32 )

		var num_digits = 805 - first
		var lead_exp = num_digits - 1 + base_exp

		var keep = precision
		if not general then
			keep += 1
		endif
		if fixed then
			keep += lead_exp
		endif
		var max_digits = num_digits
		if keep < num_digits then
			max_digits = keep
		endif

		if max_digits < 1 then
			var round_up = false
			if max_digits = 0 then
				round_up = digits[first] > 53 as Char8 or ( digits[first] = 53 as Char8 and std.__zmij.any_nonzero_big( digits, first + 1, first + num_digits ) )
			endif
			if round_up then
				digits[0] = 49 as Char8
				lead_exp = -precision
			else
				digits[0] = 48 as Char8
				lead_exp = 0
			endif
			first = 0
			num_digits = 1
		elseif num_digits > max_digits then
			var dropped = digits[first + max_digits]
			var round_up = dropped > 53 as Char8
			if dropped = 53 as Char8 then
				var prev_odd = ( ( ( digits[first + max_digits - 1] as UInt8 ) - ( 48 as UInt8 ) ) & ( 1 as UInt8 ) ) <> ( 0 as UInt8 )
				round_up = prev_odd or std.__zmij.any_nonzero_big( digits, first + max_digits + 1, first + num_digits )
			endif
			num_digits = max_digits
			if round_up then
				var q = first + max_digits - 1
				while q >= first and digits[q] = 57 as Char8
					digits[q] = 48 as Char8
					q -= 1
				wend
				if q < first then
					first -= 1
					digits[first] = 49 as Char8
					lead_exp += 1
				else
					digits[q] = ( ( digits[q] as UInt8 ) + ( 1 as UInt8 ) ) as Char8
				endif
			endif
		endif

		var decimal_places = precision
		var num_tail_zeros = 0
		if general then
			while num_digits > 1 and digits[first + num_digits - 1] = 48 as Char8
				num_digits -= 1
			wend
			fixed = lead_exp >= -4 and lead_exp < precision
			decimal_places = num_digits - lead_exp - 1
		elseif fmt_kind = 2 then
			num_tail_zeros = precision - num_digits + 1
		endif
		std.__zmij.write_number_big( w, digits, first, num_digits, lead_exp, fixed, decimal_places, num_tail_zeros )
	endfunction

	' fmt_kind: 0 = general, 1 = fixed, 2 = scientific; precision >= 0
	unsafe function write_precise_handle( dst as Handle, limit as Int64, negative as Boolean, raw_exp as Int64, bin_sig as UInt64, exp_mask as Int64, exp_offset as Int64, num_sig_bits as Int64, implicit_bit as UInt64, precision as Int64, fmt_kind as Int64 ) as Int64
		if limit < 0 then
			return -1
		endif
		var eff_prec = precision
		if fmt_kind = 0 and eff_prec = 0 then
			eff_prec = 1
		endif

		if raw_exp = exp_mask then
			var w = std.__zmij.Writer( dst, limit )
			if bin_sig <> 0u then
				w.put_char( 110 as Char8 )
				w.put_char( 97 as Char8 )
				w.put_char( 110 as Char8 )
			else
				if negative then
					w.put_char( 45 as Char8 )
				endif
				w.put_char( 105 as Char8 )
				w.put_char( 110 as Char8 )
				w.put_char( 102 as Char8 )
			endif
			if w.count > limit then
				return -1
			endif
			return w.count
		endif

		if raw_exp = 0 and bin_sig = 0u then
			var w = std.__zmij.Writer( dst, limit )
			if negative then
				w.put_char( 45 as Char8 )
			endif
			w.put_char( 48 as Char8 )
			if fmt_kind <> 0 and eff_prec > 0 then
				w.put_char( 46 as Char8 )
				w.put_zeros( eff_prec )
			endif
			if fmt_kind = 2 then
				w.put_exp( 0 )
			endif
			if w.count > limit then
				return -1
			endif
			return w.count
		endif

		var digits_bits = num_sig_bits + 1
		var max_fast = 18
		if fmt_kind = 2 then
			max_fast = 17
		endif
		if eff_prec <= max_fast then
			var norm_sig = bin_sig
			var norm_exp = raw_exp
			if raw_exp = 0 then
				var lz = norm_sig.count_leading_zeros( ) as Int64
				var shift = lz - ( 63 - num_sig_bits )
				norm_sig = norm_sig << shift
				norm_exp = 1 - shift
			else
				norm_sig = norm_sig | implicit_bit
			endif
			var bin_exp = norm_exp - exp_offset
			var need = 42
			if limit >= need then
				var pos = 0
				if negative then
					std.sys.store( dst, 45 as Char8 )
					pos = 1
				endif
				var wrote as Int64
				if fmt_kind = 2 then
					wrote = std.__zmij.write_scientific_raw( std.sys.offset( dst, pos ), norm_sig, bin_exp, num_sig_bits, digits_bits, eff_prec )
				elseif fmt_kind = 1 then
					wrote = std.__zmij.write_fixed_raw( std.sys.offset( dst, pos ), norm_sig, bin_exp, num_sig_bits, digits_bits, eff_prec )
				else
					wrote = std.__zmij.write_general_raw( std.sys.offset( dst, pos ), norm_sig, bin_exp, num_sig_bits, digits_bits, eff_prec )
				endif
				if wrote >= 0 then
					return pos + wrote
				endif
			else
				var tmp as Char8[const 48]
				var tdst = std.sys.handle_to( tmp )
				var pos = 0
				if negative then
					std.sys.store( tdst, 45 as Char8 )
					pos = 1
				endif
				var wrote as Int64
				if fmt_kind = 2 then
					wrote = std.__zmij.write_scientific_raw( std.sys.offset( tdst, pos ), norm_sig, bin_exp, num_sig_bits, digits_bits, eff_prec )
				elseif fmt_kind = 1 then
					wrote = std.__zmij.write_fixed_raw( std.sys.offset( tdst, pos ), norm_sig, bin_exp, num_sig_bits, digits_bits, eff_prec )
				else
					wrote = std.__zmij.write_general_raw( std.sys.offset( tdst, pos ), norm_sig, bin_exp, num_sig_bits, digits_bits, eff_prec )
				endif
				if wrote >= 0 then
					var total = pos + wrote
					if total > limit then
						return -1
					endif
					var k = 0
					while k < total
						std.sys.store( std.sys.offset( dst, k ), tmp[k] )
						k += 1
					wend
					return total
				endif
			endif
		endif

		var w = std.__zmij.Writer( dst, limit )
		if negative then
			w.put_char( 45 as Char8 )
		endif
		var bin_exp as Int64
		if raw_exp = 0 then
			bin_exp = 1 - exp_offset
		else
			bin_exp = raw_exp - exp_offset
			bin_sig = bin_sig | implicit_bit
		endif
		std.__zmij.write_big_core( w, bin_sig, bin_exp, eff_prec, fmt_kind )
		if w.count > limit then
			return -1
		endif
		return w.count
	endfunction

	' Shortest fixed format (precision < 0 with CharsFormat.fixed)
	unsafe function write_shortest_fixed_handle( dst as Handle, limit as Int64, negative as Boolean, raw_exp as Int64, bin_sig as UInt64, exp_mask as Int64, exp_offset as Int64, num_sig_bits as Int64, implicit_bit as UInt64, is_f64 as Boolean ) as Int64
		if raw_exp = exp_mask or ( raw_exp = 0 and bin_sig = 0u ) then
			return std.__zmij.write_precise_handle( dst, limit, negative, raw_exp, bin_sig, exp_mask, exp_offset, num_sig_bits, implicit_bit, 0, 1 )
		endif
		var dec as std.__zmij.ShortestDec
		if is_f64 then
			if raw_exp = 0 then
				dec = std.__zmij.to_decimal_double( bin_sig, 1, true )
			else
				dec = std.__zmij.to_decimal_double( bin_sig | implicit_bit, raw_exp, bin_sig <> 0u )
			endif
		else
			if raw_exp = 0 then
				dec = std.__zmij.to_decimal_float( bin_sig, 1, true )
			else
				dec = std.__zmij.to_decimal_float( bin_sig | implicit_bit, raw_exp, bin_sig <> 0u )
			endif
		endif
		var ld = 0u
		if dec.has_last_digit then
			ld = dec.last_digit as UInt64
		endif
		var sig = dec.sig * 10u + ld
		var exp = dec.exp
		while sig % 10u = 0u
			sig = sig / 10u
			exp += 1
		wend
		var digits as Char8[const 24]
		var first = 24
		var s = sig
		repeat
			first -= 1
			digits[first] = ( 48u + s % 10u ) as Char8
			s = s / 10u
		until s = 0u
		var num_digits = 24 - first
		var lead_exp = exp + num_digits - 1
		if lead_exp >= num_digits - 1 then
			return std.__zmij.write_precise_handle( dst, limit, negative, raw_exp, bin_sig, exp_mask, exp_offset, num_sig_bits, implicit_bit, 0, 1 )
		endif
		var w = std.__zmij.Writer( dst, limit )
		if negative then
			w.put_char( 45 as Char8 )
		endif
		var point_pos = lead_exp + 1
		var num_int_digits = 0
		if point_pos <= 0 then
			w.put_char( 48 as Char8 )
		else
			num_int_digits = point_pos
			var i = 0
			while i < num_int_digits
				w.put_char( digits[first + i] )
				i += 1
			wend
		endif
		w.put_char( 46 as Char8 )
		if point_pos < 0 then
			w.put_zeros( -point_pos )
		endif
		var j = num_int_digits
		while j < num_digits
			w.put_char( digits[first + j] )
			j += 1
		wend
		if w.count > limit then
			return -1
		endif
		return w.count
	endfunction

	unsafe function write_double_to_handle( dst as Handle, limit as Int64, value as Float64, fmt_kind as Int64, precision as Int64 ) as Int64
		if limit < 0 then
			return -1
		endif
		if precision < 0 then
			if fmt_kind = 1 then
				var bits = std.bit_cast( UInt64, value )
				return std.__zmij.write_shortest_fixed_handle( dst, limit, ( bits >> 63 ) <> 0u, ( ( bits >> 52 ) & &H7ffu ) as Int64, bits & &Hfffffffffffffu, 2047, 1075, 52, 1u << 52, true )
			endif
			var force_sci = fmt_kind = 2
			if limit >= 32 then
				return std.__zmij.write_double_shortest_raw( dst, value, force_sci )
			endif
			var tmp as Char8[const 36]
			var total = std.__zmij.write_double_shortest_raw( std.sys.handle_to( tmp ), value, force_sci )
			if total > limit then
				return -1
			endif
			var i = 0
			while i < total
				std.sys.store( std.sys.offset( dst, i ), tmp[i] )
				i += 1
			wend
			return total
		endif
		var bits = std.bit_cast( UInt64, value )
		return std.__zmij.write_precise_handle( dst, limit, ( bits >> 63 ) <> 0u, ( ( bits >> 52 ) & &H7ffu ) as Int64, bits & &Hfffffffffffffu, 2047, 1075, 52, 1u << 52, precision, fmt_kind )
	endfunction

	unsafe function write_float_to_handle( dst as Handle, limit as Int64, value as Float32, fmt_kind as Int64, precision as Int64 ) as Int64
		if limit < 0 then
			return -1
		endif
		if precision < 0 then
			if fmt_kind = 1 then
				var bits = std.bit_cast( UInt32, value ) as UInt64
				return std.__zmij.write_shortest_fixed_handle( dst, limit, ( bits >> 31 ) <> 0u, ( ( bits >> 23 ) & &Hffu ) as Int64, bits & &H7fffffu, 255, 150, 23, 1u << 23, false )
			endif
			var force_sci = fmt_kind = 2
			if limit >= 24 then
				return std.__zmij.write_float_shortest_raw( dst, value, force_sci )
			endif
			var tmp as Char8[const 24]
			var total = std.__zmij.write_float_shortest_raw( std.sys.handle_to( tmp ), value, force_sci )
			if total > limit then
				return -1
			endif
			var i = 0
			while i < total
				std.sys.store( std.sys.offset( dst, i ), tmp[i] )
				i += 1
			wend
			return total
		endif
		var bits = std.bit_cast( UInt32, value ) as UInt64
		return std.__zmij.write_precise_handle( dst, limit, ( bits >> 31 ) <> 0u, ( ( bits >> 23 ) & &Hffu ) as Int64, bits & &H7fffffu, 255, 150, 23, 1u << 23, precision, fmt_kind )
	endfunction
endnamespace

' The shortest text that reads back as the value, such as 0.1, 2, 1e+16, inf or
' nan.  Gives how many units it wrote, or -1 when they do not fit.  32 are enough
unsafe function __Float64ToChars( value as Float64, units as Char8[] mutable, capacity as Int64 ) as Int64
	if capacity < 0 then
		return -1
	endif
	var limit = capacity
	if units.size( ) < limit then
		limit = units.size( )
	endif
	return std.__zmij.write_double_to_handle( std.sys.handle_to( units ), limit, value, 0, -1 )
endfunction

unsafe function __Float32ToChars( value as Float32, units as Char8[] mutable, capacity as Int64 ) as Int64
	if capacity < 0 then
		return -1
	endif
	var limit = capacity
	if units.size( ) < limit then
		limit = units.size( )
	endif
	return std.__zmij.write_float_to_handle( std.sys.handle_to( units ), limit, value, 0, -1 )
endfunction

' With precision digits after the point, in fixed or scientific notation; a
' negative precision is the shortest.  320 units more than the precision are enough
unsafe function __Float64ToCharsPrecise( value as Float64, units as Char8[] mutable, capacity as Int64, precision as Int64, scientific as Boolean ) as Int64
	if capacity < 0 then
		return -1
	endif
	var limit = capacity
	if units.size( ) < limit then
		limit = units.size( )
	endif
	var fmt_kind = 1
	if scientific then
		fmt_kind = 2
	endif
	return std.__zmij.write_double_to_handle( std.sys.handle_to( units ), limit, value, fmt_kind, precision )
endfunction

unsafe function __Float32ToCharsPrecise( value as Float32, units as Char8[] mutable, capacity as Int64, precision as Int64, scientific as Boolean ) as Int64
	if capacity < 0 then
		return -1
	endif
	var limit = capacity
	if units.size( ) < limit then
		limit = units.size( )
	endif
	var fmt_kind = 1
	if scientific then
		fmt_kind = 2
	endif
	return std.__zmij.write_float_to_handle( std.sys.handle_to( units ), limit, value, fmt_kind, precision )
endfunction
