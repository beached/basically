' ----------------------------------------------------------------------------
' Floating-point from text (Mushtak & Lemire Eisel-Lemire + decimal fallback)
' Ported from daw_json_link (Boost Software License 1.0)
' ----------------------------------------------------------------------------

namespace std.__from_chars_fp
	' 128-bit normalized powers of 5 for exponents in [-342, 308]
	const pow5_hi = {
		&Heef453d6923bd65au, &H9558b4661b6565f8u, &Hbaaee17fa23ebf76u, &He95a99df8ace6f53u, &H91d8a02bb6c10594u, &Hb64ec836a47146f9u, &He3e27a444d8d98b7u, &H8e6d8c6ab0787f72u,
		&Hb208ef855c969f4fu, &Hde8b2b66b3bc4723u, &H8b16fb203055ac76u, &Haddcb9e83c6b1793u, &Hd953e8624b85dd78u, &H87d4713d6f33aa6bu, &Ha9c98d8ccb009506u, &Hd43bf0effdc0ba48u,
		&H84a57695fe98746du, &Ha5ced43b7e3e9188u, &Hcf42894a5dce35eau, &H818995ce7aa0e1b2u, &Ha1ebfb4219491a1fu, &Hca66fa129f9b60a6u, &Hfd00b897478238d0u, &H9e20735e8cb16382u,
		&Hc5a890362fddbc62u, &Hf712b443bbd52b7bu, &H9a6bb0aa55653b2du, &Hc1069cd4eabe89f8u, &Hf148440a256e2c76u, &H96cd2a865764dbcau, &Hbc807527ed3e12bcu, &Heba09271e88d976bu,
		&H93445b8731587ea3u, &Hb8157268fdae9e4cu, &He61acf033d1a45dfu, &H8fd0c16206306babu, &Hb3c4f1ba87bc8696u, &He0b62e2929aba83cu, &H8c71dcd9ba0b4925u, &Haf8e5410288e1b6fu,
		&Hdb71e91432b1a24au, &H892731ac9faf056eu, &Hab70fe17c79ac6cau, &Hd64d3d9db981787du, &H85f0468293f0eb4eu, &Ha76c582338ed2621u, &Hd1476e2c07286faau, &H82cca4db847945cau,
		&Ha37fce126597973cu, &Hcc5fc196fefd7d0cu, &Hff77b1fcbebcdc4fu, &H9faacf3df73609b1u, &Hc795830d75038c1du, &Hf97ae3d0d2446f25u, &H9becce62836ac577u, &Hc2e801fb244576d5u,
		&Hf3a20279ed56d48au, &H9845418c345644d6u, &Hbe5691ef416bd60cu, &Hedec366b11c6cb8fu, &H94b3a202eb1c3f39u, &Hb9e08a83a5e34f07u, &He858ad248f5c22c9u, &H91376c36d99995beu,
		&Hb58547448ffffb2du, &He2e69915b3fff9f9u, &H8dd01fad907ffc3bu, &Hb1442798f49ffb4au, &Hdd95317f31c7fa1du, &H8a7d3eef7f1cfc52u, &Had1c8eab5ee43b66u, &Hd863b256369d4a40u,
		&H873e4f75e2224e68u, &Ha90de3535aaae202u, &Hd3515c2831559a83u, &H8412d9991ed58091u, &Ha5178fff668ae0b6u, &Hce5d73ff402d98e3u, &H80fa687f881c7f8eu, &Ha139029f6a239f72u,
		&Hc987434744ac874eu, &Hfbe9141915d7a922u, &H9d71ac8fada6c9b5u, &Hc4ce17b399107c22u, &Hf6019da07f549b2bu, &H99c102844f94e0fbu, &Hc0314325637a1939u, &Hf03d93eebc589f88u,
		&H96267c7535b763b5u, &Hbbb01b9283253ca2u, &Hea9c227723ee8bcbu, &H92a1958a7675175fu, &Hb749faed14125d36u, &He51c79a85916f484u, &H8f31cc0937ae58d2u, &Hb2fe3f0b8599ef07u,
		&Hdfbdcece67006ac9u, &H8bd6a141006042bdu, &Haecc49914078536du, &Hda7f5bf590966848u, &H888f99797a5e012du, &Haab37fd7d8f58178u, &Hd5605fcdcf32e1d6u, &H855c3be0a17fcd26u,
		&Ha6b34ad8c9dfc06fu, &Hd0601d8efc57b08bu, &H823c12795db6ce57u, &Ha2cb1717b52481edu, &Hcb7ddcdda26da268u, &Hfe5d54150b090b02u, &H9efa548d26e5a6e1u, &Hc6b8e9b0709f109au,
		&Hf867241c8cc6d4c0u, &H9b407691d7fc44f8u, &Hc21094364dfb5636u, &Hf294b943e17a2bc4u, &H979cf3ca6cec5b5au, &Hbd8430bd08277231u, &Hece53cec4a314ebdu, &H940f4613ae5ed136u,
		&Hb913179899f68584u, &He757dd7ec07426e5u, &H9096ea6f3848984fu, &Hb4bca50b065abe63u, &He1ebce4dc7f16dfbu, &H8d3360f09cf6e4bdu, &Hb080392cc4349decu, &Hdca04777f541c567u,
		&H89e42caaf9491b60u, &Hac5d37d5b79b6239u, &Hd77485cb25823ac7u, &H86a8d39ef77164bcu, &Ha8530886b54dbdebu, &Hd267caa862a12d66u, &H8380dea93da4bc60u, &Ha46116538d0deb78u,
		&Hcd795be870516656u, &H806bd9714632dff6u, &Ha086cfcd97bf97f3u, &Hc8a883c0fdaf7df0u, &Hfad2a4b13d1b5d6cu, &H9cc3a6eec6311a63u, &Hc3f490aa77bd60fcu, &Hf4f1b4d515acb93bu,
		&H991711052d8bf3c5u, &Hbf5cd54678eef0b6u, &Hef340a98172aace4u, &H9580869f0e7aac0eu, &Hbae0a846d2195712u, &He998d258869facd7u, &H91ff83775423cc06u, &Hb67f6455292cbf08u,
		&He41f3d6a7377eecau, &H8e938662882af53eu, &Hb23867fb2a35b28du, &Hdec681f9f4c31f31u, &H8b3c113c38f9f37eu, &Hae0b158b4738705eu, &Hd98ddaee19068c76u, &H87f8a8d4cfa417c9u,
		&Ha9f6d30a038d1dbcu, &Hd47487cc8470652bu, &H84c8d4dfd2c63f3bu, &Ha5fb0a17c777cf09u, &Hcf79cc9db955c2ccu, &H81ac1fe293d599bfu, &Ha21727db38cb002fu, &Hca9cf1d206fdc03bu,
		&Hfd442e4688bd304au, &H9e4a9cec15763e2eu, &Hc5dd44271ad3cdbau, &Hf7549530e188c128u, &H9a94dd3e8cf578b9u, &Hc13a148e3032d6e7u, &Hf18899b1bc3f8ca1u, &H96f5600f15a7b7e5u,
		&Hbcb2b812db11a5deu, &Hebdf661791d60f56u, &H936b9fcebb25c995u, &Hb84687c269ef3bfbu, &He65829b3046b0afau, &H8ff71a0fe2c2e6dcu, &Hb3f4e093db73a093u, &He0f218b8d25088b8u,
		&H8c974f7383725573u, &Hafbd2350644eeacfu, &Hdbac6c247d62a583u, &H894bc396ce5da772u, &Hab9eb47c81f5114fu, &Hd686619ba27255a2u, &H8613fd0145877585u, &Ha798fc4196e952e7u,
		&Hd17f3b51fca3a7a0u, &H82ef85133de648c4u, &Ha3ab66580d5fdaf5u, &Hcc963fee10b7d1b3u, &Hffbbcfe994e5c61fu, &H9fd561f1fd0f9bd3u, &Hc7caba6e7c5382c8u, &Hf9bd690a1b68637bu,
		&H9c1661a651213e2du, &Hc31bfa0fe5698db8u, &Hf3e2f893dec3f126u, &H986ddb5c6b3a76b7u, &Hbe89523386091465u, &Hee2ba6c0678b597fu, &H94db483840b717efu, &Hba121a4650e4ddebu,
		&He896a0d7e51e1566u, &H915e2486ef32cd60u, &Hb5b5ada8aaff80b8u, &He3231912d5bf60e6u, &H8df5efabc5979c8fu, &Hb1736b96b6fd83b3u, &Hddd0467c64bce4a0u, &H8aa22c0dbef60ee4u,
		&Had4ab7112eb3929du, &Hd89d64d57a607744u, &H87625f056c7c4a8bu, &Ha93af6c6c79b5d2du, &Hd389b47879823479u, &H843610cb4bf160cbu, &Ha54394fe1eedb8feu, &Hce947a3da6a9273eu,
		&H811ccc668829b887u, &Ha163ff802a3426a8u, &Hc9bcff6034c13052u, &Hfc2c3f3841f17c67u, &H9d9ba7832936edc0u, &Hc5029163f384a931u, &Hf64335bcf065d37du, &H99ea0196163fa42eu,
		&Hc06481fb9bcf8d39u, &Hf07da27a82c37088u, &H964e858c91ba2655u, &Hbbe226efb628afeau, &Headab0aba3b2dbe5u, &H92c8ae6b464fc96fu, &Hb77ada0617e3bbcbu, &He55990879ddcaabdu,
		&H8f57fa54c2a9eab6u, &Hb32df8e9f3546564u, &Hdff9772470297ebdu, &H8bfbea76c619ef36u, &Haefae51477a06b03u, &Hdab99e59958885c4u, &H88b402f7fd75539bu, &Haae103b5fcd2a881u,
		&Hd59944a37c0752a2u, &H857fcae62d8493a5u, &Ha6dfbd9fb8e5b88eu, &Hd097ad07a71f26b2u, &H825ecc24c873782fu, &Ha2f67f2dfa90563bu, &Hcbb41ef979346bcau, &Hfea126b7d78186bcu,
		&H9f24b832e6b0f436u, &Hc6ede63fa05d3143u, &Hf8a95fcf88747d94u, &H9b69dbe1b548ce7cu, &Hc24452da229b021bu, &Hf2d56790ab41c2a2u, &H97c560ba6b0919a5u, &Hbdb6b8e905cb600fu,
		&Hed246723473e3813u, &H9436c0760c86e30bu, &Hb94470938fa89bceu, &He7958cb87392c2c2u, &H90bd77f3483bb9b9u, &Hb4ecd5f01a4aa828u, &He2280b6c20dd5232u, &H8d590723948a535fu,
		&Hb0af48ec79ace837u, &Hdcdb1b2798182244u, &H8a08f0f8bf0f156bu, &Hac8b2d36eed2dac5u, &Hd7adf884aa879177u, &H86ccbb52ea94baeau, &Ha87fea27a539e9a5u, &Hd29fe4b18e88640eu,
		&H83a3eeeef9153e89u, &Ha48ceaaab75a8e2bu, &Hcdb02555653131b6u, &H808e17555f3ebf11u, &Ha0b19d2ab70e6ed6u, &Hc8de047564d20a8bu, &Hfb158592be068d2eu, &H9ced737bb6c4183du,
		&Hc428d05aa4751e4cu, &Hf53304714d9265dfu, &H993fe2c6d07b7fabu, &Hbf8fdb78849a5f96u, &Hef73d256a5c0f77cu, &H95a8637627989aadu, &Hbb127c53b17ec159u, &He9d71b689dde71afu,
		&H9226712162ab070du, &Hb6b00d69bb55c8d1u, &He45c10c42a2b3b05u, &H8eb98a7a9a5b04e3u, &Hb267ed1940f1c61cu, &Hdf01e85f912e37a3u, &H8b61313bbabce2c6u, &Hae397d8aa96c1b77u,
		&Hd9c7dced53c72255u, &H881cea14545c7575u, &Haa242499697392d2u, &Hd4ad2dbfc3d07787u, &H84ec3c97da624ab4u, &Ha6274bbdd0fadd61u, &Hcfb11ead453994bau, &H81ceb32c4b43fcf4u,
		&Ha2425ff75e14fc31u, &Hcad2f7f5359a3b3eu, &Hfd87b5f28300ca0du, &H9e74d1b791e07e48u, &Hc612062576589ddau, &Hf79687aed3eec551u, &H9abe14cd44753b52u, &Hc16d9a0095928a27u,
		&Hf1c90080baf72cb1u, &H971da05074da7beeu, &Hbce5086492111aeau, &Hec1e4a7db69561a5u, &H9392ee8e921d5d07u, &Hb877aa3236a4b449u, &He69594bec44de15bu, &H901d7cf73ab0acd9u,
		&Hb424dc35095cd80fu, &He12e13424bb40e13u, &H8cbccc096f5088cbu, &Hafebff0bcb24aafeu, &Hdbe6fecebdedd5beu, &H89705f4136b4a597u, &Habcc77118461cefcu, &Hd6bf94d5e57a42bcu,
		&H8637bd05af6c69b5u, &Ha7c5ac471b478423u, &Hd1b71758e219652bu, &H83126e978d4fdf3bu, &Ha3d70a3d70a3d70au, &Hccccccccccccccccu, &H8000000000000000u, &Ha000000000000000u,
		&Hc800000000000000u, &Hfa00000000000000u, &H9c40000000000000u, &Hc350000000000000u, &Hf424000000000000u, &H9896800000000000u, &Hbebc200000000000u, &Hee6b280000000000u,
		&H9502f90000000000u, &Hba43b74000000000u, &He8d4a51000000000u, &H9184e72a00000000u, &Hb5e620f480000000u, &He35fa931a0000000u, &H8e1bc9bf04000000u, &Hb1a2bc2ec5000000u,
		&Hde0b6b3a76400000u, &H8ac7230489e80000u, &Had78ebc5ac620000u, &Hd8d726b7177a8000u, &H878678326eac9000u, &Ha968163f0a57b400u, &Hd3c21bcecceda100u, &H84595161401484a0u,
		&Ha56fa5b99019a5c8u, &Hcecb8f27f4200f3au, &H813f3978f8940984u, &Ha18f07d736b90be5u, &Hc9f2c9cd04674edeu, &Hfc6f7c4045812296u, &H9dc5ada82b70b59du, &Hc5371912364ce305u,
		&Hf684df56c3e01bc6u, &H9a130b963a6c115cu, &Hc097ce7bc90715b3u, &Hf0bdc21abb48db20u, &H96769950b50d88f4u, &Hbc143fa4e250eb31u, &Heb194f8e1ae525fdu, &H92efd1b8d0cf37beu,
		&Hb7abc627050305adu, &He596b7b0c643c719u, &H8f7e32ce7bea5c6fu, &Hb35dbf821ae4f38bu, &He0352f62a19e306eu, &H8c213d9da502de45u, &Haf298d050e4395d6u, &Hdaf3f04651d47b4cu,
		&H88d8762bf324cd0fu, &Hab0e93b6efee0053u, &Hd5d238a4abe98068u, &H85a36366eb71f041u, &Ha70c3c40a64e6c51u, &Hd0cf4b50cfe20765u, &H82818f1281ed449fu, &Ha321f2d7226895c7u,
		&Hcbea6f8ceb02bb39u, &Hfee50b7025c36a08u, &H9f4f2726179a2245u, &Hc722f0ef9d80aad6u, &Hf8ebad2b84e0d58bu, &H9b934c3b330c8577u, &Hc2781f49ffcfa6d5u, &Hf316271c7fc3908au,
		&H97edd871cfda3a56u, &Hbde94e8e43d0c8ecu, &Hed63a231d4c4fb27u, &H945e455f24fb1cf8u, &Hb975d6b6ee39e436u, &He7d34c64a9c85d44u, &H90e40fbeea1d3a4au, &Hb51d13aea4a488ddu,
		&He264589a4dcdab14u, &H8d7eb76070a08aecu, &Hb0de65388cc8ada8u, &Hdd15fe86affad912u, &H8a2dbf142dfcc7abu, &Hacb92ed9397bf996u, &Hd7e77a8f87daf7fbu, &H86f0ac99b4e8dafdu,
		&Ha8acd7c0222311bcu, &Hd2d80db02aabd62bu, &H83c7088e1aab65dbu, &Ha4b8cab1a1563f52u, &Hcde6fd5e09abcf26u, &H80b05e5ac60b6178u, &Ha0dc75f1778e39d6u, &Hc913936dd571c84cu,
		&Hfb5878494ace3a5fu, &H9d174b2dcec0e47bu, &Hc45d1df942711d9au, &Hf5746577930d6500u, &H9968bf6abbe85f20u, &Hbfc2ef456ae276e8u, &Hefb3ab16c59b14a2u, &H95d04aee3b80ece5u,
		&Hbb445da9ca61281fu, &Hea1575143cf97226u, &H924d692ca61be758u, &Hb6e0c377cfa2e12eu, &He498f455c38b997au, &H8edf98b59a373fecu, &Hb2977ee300c50fe7u, &Hdf3d5e9bc0f653e1u,
		&H8b865b215899f46cu, &Hae67f1e9aec07187u, &Hda01ee641a708de9u, &H884134fe908658b2u, &Haa51823e34a7eedeu, &Hd4e5e2cdc1d1ea96u, &H850fadc09923329eu, &Ha6539930bf6bff45u,
		&Hcfe87f7cef46ff16u, &H81f14fae158c5f6eu, &Ha26da3999aef7749u, &Hcb090c8001ab551cu, &Hfdcb4fa002162a63u, &H9e9f11c4014dda7eu, &Hc646d63501a1511du, &Hf7d88bc24209a565u,
		&H9ae757596946075fu, &Hc1a12d2fc3978937u, &Hf209787bb47d6b84u, &H9745eb4d50ce6332u, &Hbd176620a501fbffu, &Hec5d3fa8ce427affu, &H93ba47c980e98cdfu, &Hb8a8d9bbe123f017u,
		&He6d3102ad96cec1du, &H9043ea1ac7e41392u, &Hb454e4a179dd1877u, &He16a1dc9d8545e94u, &H8ce2529e2734bb1du, &Hb01ae745b101e9e4u, &Hdc21a1171d42645du, &H899504ae72497ebau,
		&Habfa45da0edbde69u, &Hd6f8d7509292d603u, &H865b86925b9bc5c2u, &Ha7f26836f282b732u, &Hd1ef0244af2364ffu, &H8335616aed761f1fu, &Ha402b9c5a8d3a6e7u, &Hcd036837130890a1u,
		&H802221226be55a64u, &Ha02aa96b06deb0fdu, &Hc83553c5c8965d3du, &Hfa42a8b73abbf48cu, &H9c69a97284b578d7u, &Hc38413cf25e2d70du, &Hf46518c2ef5b8cd1u, &H98bf2f79d5993802u,
		&Hbeeefb584aff8603u, &Heeaaba2e5dbf6784u, &H952ab45cfa97a0b2u, &Hba756174393d88dfu, &He912b9d1478ceb17u, &H91abb422ccb812eeu, &Hb616a12b7fe617aau, &He39c49765fdf9d94u,
		&H8e41ade9fbebc27du, &Hb1d219647ae6b31cu, &Hde469fbd99a05fe3u, &H8aec23d680043beeu, &Hada72ccc20054ae9u, &Hd910f7ff28069da4u, &H87aa9aff79042286u, &Ha99541bf57452b28u,
		&Hd3fa922f2d1675f2u, &H847c9b5d7c2e09b7u, &Ha59bc234db398c25u, &Hcf02b2c21207ef2eu, &H8161afb94b44f57du, &Ha1ba1ba79e1632dcu, &Hca28a291859bbf93u, &Hfcb2cb35e702af78u,
		&H9defbf01b061adabu, &Hc56baec21c7a1916u, &Hf6c69a72a3989f5bu, &H9a3c2087a63f6399u, &Hc0cb28a98fcf3c7fu, &Hf0fdf2d3f3c30b9fu, &H969eb7c47859e743u, &Hbc4665b596706114u,
		&Heb57ff22fc0c7959u, &H9316ff75dd87cbd8u, &Hb7dcbf5354e9beceu, &He5d3ef282a242e81u, &H8fa475791a569d10u, &Hb38d92d760ec4455u, &He070f78d3927556au, &H8c469ab843b89562u,
		&Haf58416654a6babbu, &Hdb2e51bfe9d0696au, &H88fcf317f22241e2u, &Hab3c2fddeeaad25au, &Hd60b3bd56a5586f1u, &H85c7056562757456u, &Ha738c6bebb12d16cu, &Hd106f86e69d785c7u,
		&H82a45b450226b39cu, &Ha34d721642b06084u, &Hcc20ce9bd35c78a5u, &Hff290242c83396ceu, &H9f79a169bd203e41u, &Hc75809c42c684dd1u, &Hf92e0c3537826145u, &H9bbcc7a142b17ccbu,
		&Hc2abf989935ddbfeu, &Hf356f7ebf83552feu, &H98165af37b2153deu, &Hbe1bf1b059e9a8d6u, &Heda2ee1c7064130cu, &H9485d4d1c63e8be7u, &Hb9a74a0637ce2ee1u, &He8111c87c5c1ba99u,
		&H910ab1d4db9914a0u, &Hb54d5e4a127f59c8u, &He2a0b5dc971f303au, &H8da471a9de737e24u, &Hb10d8e1456105dadu, &Hdd50f1996b947518u, &H8a5296ffe33cc92fu, &Hace73cbfdc0bfb7bu,
		&Hd8210befd30efa5au, &H8714a775e3e95c78u, &Ha8d9d1535ce3b396u, &Hd31045a8341ca07cu, &H83ea2b892091e44du, &Ha4e4b66b68b65d60u, &Hce1de40642e3f4b9u, &H80d2ae83e9ce78f3u,
		&Ha1075a24e4421730u, &Hc94930ae1d529cfcu, &Hfb9b7cd9a4a7443cu, &H9d412e0806e88aa5u, &Hc491798a08a2ad4eu, &Hf5b5d7ec8acb58a2u, &H9991a6f3d6bf1765u, &Hbff610b0cc6edd3fu,
		&Heff394dcff8a948eu, &H95f83d0a1fb69cd9u, &Hbb764c4ca7a4440fu, &Hea53df5fd18d5513u, &H92746b9be2f8552cu, &Hb7118682dbb66a77u, &He4d5e82392a40515u, &H8f05b1163ba6832du,
		&Hb2c71d5bca9023f8u, &Hdf78e4b2bd342cf6u, &H8bab8eefb6409c1au, &Hae9672aba3d0c320u, &Hda3c0f568cc4f3e8u, &H8865899617fb1871u, &Haa7eebfb9df9de8du, &Hd51ea6fa85785631u,
		&H8533285c936b35deu, &Ha67ff273b8460356u, &Hd01fef10a657842cu, &H8213f56a67f6b29bu, &Ha298f2c501f45f42u, &Hcb3f2f7642717713u, &Hfe0efb53d30dd4d7u, &H9ec95d1463e8a506u,
		&Hc67bb4597ce2ce48u, &Hf81aa16fdc1b81dau, &H9b10a4e5e9913128u, &Hc1d4ce1f63f57d72u, &Hf24a01a73cf2dccfu, &H976e41088617ca01u, &Hbd49d14aa79dbc82u, &Hec9c459d51852ba2u,
		&H93e1ab8252f33b45u, &Hb8da1662e7b00a17u, &He7109bfba19c0c9du, &H906a617d450187e2u, &Hb484f9dc9641e9dau, &He1a63853bbd26451u, &H8d07e33455637eb2u, &Hb049dc016abc5e5fu,
		&Hdc5c5301c56b75f7u, &H89b9b3e11b6329bau, &Hac2820d9623bf429u, &Hd732290fbacaf133u, &H867f59a9d4bed6c0u, &Ha81f301449ee8c70u, &Hd226fc195c6a2f8cu, &H83585d8fd9c25db7u,
		&Ha42e74f3d032f525u, &Hcd3a1230c43fb26fu, &H80444b5e7aa7cf85u, &Ha0555e361951c366u, &Hc86ab5c39fa63440u, &Hfa856334878fc150u, &H9c935e00d4b9d8d2u, &Hc3b8358109e84f07u,
		&Hf4a642e14c6262c8u, &H98e7e9cccfbd7dbdu, &Hbf21e44003acdd2cu, &Heeea5d5004981478u, &H95527a5202df0ccbu, &Hbaa718e68396cffdu, &He950df20247c83fdu, &H91d28b7416cdd27eu,
		&Hb6472e511c81471du, &He3d8f9e563a198e5u, &H8e679c2f5e44ff8fu
	} as UInt64[const 651]

	const pow5_lo = {
		&H113faa2906a13b3fu, &H4ac7ca59a424c507u, &H5d79bcf00d2df649u, &Hf4d82c2c107973dcu, &H79071b9b8a4be869u, &H9748e2826cdee284u, &Hfd1b1b2308169b25u, &Hfe30f0f5e50e20f7u,
		&Hbdbd2d335e51a935u, &Had2c788035e61382u, &H4c3bcb5021afcc31u, &Hdf4abe242a1bbf3du, &Hd71d6dad34a2af0du, &H8672648c40e5ad68u, &H680efdaf511f18c2u, &H0212bd1b2566def2u,
		&H014bb630f7604b57u, &H419ea3bd35385e2du, &H52064cac828675b9u, &H7343efebd1940993u, &H1014ebe6c5f90bf8u, &Hd41a26e077774ef6u, &H8920b098955522b4u, &H55b46e5f5d5535b0u,
		&Heb2189f734aa831du, &Ha5e9ec7501d523e4u, &H47b233c92125366eu, &H999ec0bb696e840au, &Hc00670ea43ca250du, &H380406926a5e5728u, &Hc605083704f5ecf2u, &Hf7864a44c633682eu,
		&H7ab3ee6afbe0211du, &H5960ea05bad82964u, &H6fb92487298e33bdu, &Ha5d3b6d479f8e056u, &H8f48a4899877186cu, &H331acdabfe94de87u, &H9ff0c08b7f1d0b14u, &H07ecf0ae5ee44dd9u,
		&Hc9e82cd9f69d6150u, &Hbe311c083a225cd2u, &H6dbd630a48aaf406u, &H092cbbccdad5b108u, &H25bbf56008c58ea5u, &Haf2af2b80af6f24eu, &H1af5af660db4aee1u, &H50d98d9fc890ed4du,
		&He50ff107bab528a0u, &H1e53ed49a96272c8u, &H25e8e89c13bb0f7au, &H77b191618c54e9acu, &Hd59df5b9ef6a2417u, &H4b0573286b44ad1du, &H4ee367f9430aec32u, &H229c41f793cda73fu,
		&H6b43527578c1110fu, &H830a13896b78aaa9u, &H23cc986bc656d553u, &H2cbfbe86b7ec8aa8u, &H7bf7d71432f3d6a9u, &Hdaf5ccd93fb0cc53u, &Hd1b3400f8f9cff68u, &H23100809b9c21fa1u,
		&Habd40a0c2832a78au, &H16c90c8f323f516cu, &Hae3da7d97f6792e3u, &H99cd11cfdf41779cu, &H40405643d711d583u, &H482835ea666b2572u, &Hda3243650005eecfu, &H90bed43e40076a82u,
		&H5a7744a6e804a291u, &H711515d0a205cb36u, &H0d5a5b44ca873e03u, &He858790afe9486c2u, &H626e974dbe39a872u, &Hfb0a3d212dc8128fu, &H7ce66634bc9d0b99u, &H1c1fffc1ebc44e80u,
		&Ha327ffb266b56220u, &H4bf1ff9f0062baa8u, &H6f773fc3603db4a9u, &Hcb550fb4384d21d3u, &H7e2a53a146606a48u, &H2eda7444cbfc426du, &Hfa911155fefb5308u, &H793555ab7eba27cau,
		&H4bc1558b2f3458deu, &H9eb1aaedfb016f16u, &H465e15a979c1cadcu, &H0bfacd89ec191ec9u, &Hcef980ec671f667bu, &H82b7e12780e7401au, &Hd1b2ecb8b0908810u, &H861fa7e6dcb4aa15u,
		&H67a791e093e1d49au, &He0c8bb2c5c6d24e0u, &H58fae9f773886e18u, &Haf39a475506a899eu, &H6d8406c952429603u, &Hc8e5087ba6d33b83u, &Hfb1e4a9a90880a64u, &H5cf2eea09a55067fu,
		&Hf42faa48c0ea481eu, &Hf13b94daf124da26u, &H76c53d08d6b70858u, &H54768c4b0c64ca6eu, &Ha9942f5dcf7dfd09u, &Hd3f93b35435d7c4cu, &Hc47bc5014a1a6dafu, &H359ab6419ca1091bu,
		&Hc30163d203c94b62u, &H79e0de63425dcf1du, &H985915fc12f542e4u, &H3e6f5b7b17b2939du, &Ha705992ceecf9c42u, &H50c6ff782a838353u, &Ha4f8bf5635246428u, &H871b7795e136be99u,
		&H28e2557b59846e3fu, &H331aeada2fe589cfu, &H3ff0d2c85def7621u, &H0fed077a756b53a9u, &Hd3e8495912c62894u, &H64712dd7abbbd95cu, &Hbd8d794d96aacfb3u, &Hecf0d7a0fc5583a0u,
		&Hf41686c49db57244u, &H311c2875c522ced5u, &H7d633293366b828bu, &Hae5dff9c02033197u, &Hd9f57f830283fdfcu, &Hd072df63c324fd7bu, &H4247cb9e59f71e6du, &H52d9be85f074e608u,
		&H67902e276c921f8bu, &H00ba1cd8a3db53b6u, &H80e8a40eccd228a4u, &H6122cd128006b2cdu, &H796b805720085f81u, &Hcbe3303674053bb0u, &Hbedbfc4411068a9cu, &Hee92fb5515482d44u,
		&H751bdd152d4d1c4au, &Hd262d45a78a0635du, &H86fb897116c87c34u, &Hd45d35e6ae3d4da0u, &H8974836059cca109u, &H2bd1a438703fc94bu, &H7b6306a34627ddcfu, &H1a3bc84c17b1d542u,
		&H20caba5f1d9e4a93u, &H547eb47b7282ee9cu, &He99e619a4f23aa43u, &H6405fa00e2ec94d4u, &Hde83bc408dd3dd04u, &H9624ab50b148d445u, &H3badd624dd9b0957u, &He54ca5d70a80e5d6u,
		&H5e9fcf4ccd211f4cu, &H7647c3200069671fu, &H29ecd9f40041e073u, &Hf468107100525890u, &H7182148d4066eeb4u, &Hc6f14cd848405530u, &Hb8ada00e5a506a7cu, &Ha6d90811f0e4851cu,
		&H908f4a166d1da663u, &H9a598e4e043287feu, &H40eff1e1853f29fdu, &Hd12bee59e68ef47cu, &H82bb74f8301958ceu, &He36a52363c1faf01u, &Hdc44e6c3cb279ac1u, &H29ab103a5ef8c0b9u,
		&H7415d448f6b6f0e7u, &H111b495b3464ad21u, &Hcab10dd900beec34u, &H3d5d514f40eea742u, &H0cb4a5a3112a5112u, &H47f0e785eaba72abu, &H59ed216765690f56u, &H306869c13ec3532cu,
		&H1e414218c73a13fbu, &He5d1929ef90898fau, &Hdf45f746b74abf39u, &H6b8bba8c328eb783u, &H066ea92f3f326564u, &Hc80a537b0efefebdu, &Hbd06742ce95f5f36u, &H2c48113823b73704u,
		&Hf75a15862ca504c5u, &H9a984d73dbe722fbu, &Hc13e60d0d2e0ebbau, &H318df905079926a8u, &Hfdf17746497f7052u, &Hfeb6ea8bedefa633u, &Hfe64a52ee96b8fc0u, &H3dfdce7aa3c673b0u,
		&H06bea10ca65c084eu, &H486e494fcff30a62u, &H5a89dba3c3efccfau, &Hf89629465a75e01cu, &Hf6bbb397f1135823u, &H746aa07ded582e2cu, &Ha8c2a44eb4571cdcu, &H92f34d62616ce413u,
		&H77b020baf9c81d17u, &H0ace1474dc1d122eu, &H0d819992132456bau, &H10e1fff697ed6c69u, &Hca8d3ffa1ef463c1u, &Hbd308ff8a6b17cb2u, &Hac7cb3f6d05ddbdeu, &H6bcdf07a423aa96bu,
		&H86c16c98d2c953c6u, &He871c7bf077ba8b7u, &H11471cd764ad4972u, &Hd598e40d3dd89bcfu, &H4aff1d108d4ec2c3u, &Hcedf722a585139bau, &Hc2974eb4ee658828u, &H733d226229feea32u,
		&H0806357d5a3f525fu, &Hca07c2dcb0cf26f7u, &Hfc89b393dd02f0b5u, &Hbbac2078d443ace2u, &Hd54b944b84aa4c0du, &H0a9e795e65d4df11u, &H4d4617b5ff4a16d5u, &H504bced1bf8e4e45u,
		&He45ec2862f71e1d6u, &H5d767327bb4e5a4cu, &H3a6a07f8d510f86fu, &H890489f70a55368bu, &H2b45ac74ccea842eu, &H3b0b8bc90012929du, &H09ce6ebb40173744u, &Hcc420a6a101d0515u,
		&H9fa946824a12232du, &H47939822dc96abf9u, &H59787e2b93bc56f7u, &H57eb4edb3c55b65au, &Hede622920b6b23f1u, &He95fab368e45ecedu, &H11dbcb0218ebb414u, &Hd652bdc29f26a119u,
		&H4be76d3346f0495fu, &H6f70a4400c562ddbu, &Hcb4ccd500f6bb952u, &H7e2000a41346a7a7u, &H8ed400668c0c28c8u, &H728900802f0f32fau, &H4f2b40a03ad2ffb9u, &He2f610c84987bfa8u,
		&H0dd9ca7d2df4d7c9u, &H91503d1c79720dbbu, &H75a44c6397ce912au, &Hc986afbe3ee11abau, &Hfbe85badce996168u, &Hfae27299423fb9c3u, &Hdccd879fc967d41au, &H5400e987bbc1c920u,
		&H290123e9aab23b68u, &Hf9a0b6720aaf6521u, &Hf808e40e8d5b3e69u, &Hb60b1d1230b20e04u, &Hb1c6f22b5e6f48c2u, &H1e38aeb6360b1af3u, &H25c6da63c38de1b0u, &H579c487e5a38ad0eu,
		&H2d835a9df0c6d851u, &Hf8e431456cf88e65u, &H1b8e9ecb641b58ffu, &He272467e3d222f3fu, &H5b0ed81dcc6abb0fu, &H98e947129fc2b4e9u, &H3f2398d747b36224u, &H8eec7f0d19a03aadu,
		&H1953cf68300424acu, &H5fa8c3423c052dd7u, &H3792f412cb06794du, &He2bbd88bbee40bd0u, &H5b6aceaeae9d0ec4u, &Hf245825a5a445275u, &Heed6e2f0f0d56712u, &H55464dd69685606bu,
		&Haa97e14c3c26b886u, &Hd53dd99f4b3066a8u, &He546a8038efe4029u, &Hde98520472bdd033u, &H963e66858f6d4440u, &Hdde7001379a44aa8u, &H5560c018580d5d52u, &Haab8f01e6e10b4a6u,
		&Hcab3961304ca70e8u, &H3d607b97c5fd0d22u, &H8cb89a7db77c506au, &H77f3608e92adb242u, &H55f038b237591ed3u, &H6b6c46dec52f6688u, &H2323ac4b3b3da015u, &Habec975e0a0d081au,
		&H96e7bd358c904a21u, &H7e50d64177da2e54u, &Hdde50bd1d5d0b9e9u, &H955e4ec64b44e864u, &Hbd5af13bef0b113eu, &Hecb1ad8aeacdd58eu, &H67de18eda5814af2u, &H80eacf948770ced7u,
		&Ha1258379a94d028du, &H096ee45813a04330u, &H8bca9d6e188853fcu, &H775ea264cf55347eu, &H95364afe032a819eu, &H3a83ddbd83f52205u, &Hc4926a9672793543u, &H75b7053c0f178294u,
		&H5324c68b12dd6339u, &Hd3f6fc16ebca5e04u, &H88f4bb1ca6bcf585u, &H2b31e9e3d06c32e6u, &H3aff322e62439fd0u, &H09befeb9fad487c3u, &H4c2ebe687989a9b4u, &H0f9d37014bf60a11u,
		&H538484c19ef38c95u, &H2865a5f206b06fbau, &Hf93f87b7442e45d4u, &Hf78f69a51539d749u, &Hb573440e5a884d1cu, &H31680a88f8953031u, &Hfdc20d2b36ba7c3eu, &H3d32907604691b4du,
		&Ha63f9a49c2c1b110u, &H0fcf80dc33721d54u, &Hd3c36113404ea4a9u, &H645a1cac083126eau, &H3d70a3d70a3d70a4u, &Hcccccccccccccccdu, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u, &H0000000000000000u,
		&H0000000000000000u, &H0000000000000000u, &H4000000000000000u, &H5000000000000000u, &Ha400000000000000u, &H4d00000000000000u, &Hf020000000000000u, &H6c28000000000000u,
		&Hc732000000000000u, &H3c7f400000000000u, &H4b9f100000000000u, &H1e86d40000000000u, &H1314448000000000u, &H17d955a000000000u, &H5dcfab0800000000u, &H5aa1cae500000000u,
		&Hf14a3d9e40000000u, &H6d9ccd05d0000000u, &He4820023a2000000u, &Hdda2802c8a800000u, &Hd50b2037ad200000u, &H4526f422cc340000u, &H9670b12b7f410000u, &H3c0cdd765f114000u,
		&Ha5880a69fb6ac800u, &H8eea0d047a457a00u, &H72a4904598d6d880u, &H47a6da2b7f864750u, &H999090b65f67d924u, &Hfff4b4e3f741cf6du, &Hbff8f10e7a8921a4u, &Haff72d52192b6a0du,
		&H9bf4f8a69f764490u, &H02f236d04753d5b4u, &H01d762422c946590u, &H424d3ad2b7b97ef5u, &Hd2e0898765a7deb2u, &H63cc55f49f88eb2fu, &H3cbf6b71c76b25fbu, &H8bef464e3945ef7au,
		&H97758bf0e3cbb5acu, &H3d52eeed1cbea317u, &H4ca7aaa863ee4bddu, &H8fe8caa93e74ef6au, &Hb3e2fd538e122b44u, &H60dbbca87196b616u, &Hbc8955e946fe31cdu, &H6babab6398bdbe41u,
		&Hc696963c7eed2dd1u, &Hfc1e1de5cf543ca2u, &H3b25a55f43294bcbu, &H49ef0eb713f39ebeu, &H6e3569326c784337u, &H49c2c37f07965404u, &Hdc33745ec97be906u, &H69a028bb3ded71a3u,
		&Hc40832ea0d68ce0cu, &Hf50a3fa490c30190u, &H792667c6da79e0fau, &H577001b891185938u, &Hed4c0226b55e6f86u, &H544f8158315b05b4u, &H696361ae3db1c721u, &H03bc3a19cd1e38e9u,
		&H04ab48a04065c723u, &H62eb0d64283f9c76u, &H3ba5d0bd324f8394u, &Hca8f44ec7ee36479u, &H7e998b13cf4e1ecbu, &H9e3fedd8c321a67eu, &Hc5cfe94ef3ea101eu, &Hbba1f1d158724a12u,
		&H2a8a6e45ae8edc97u, &Hf52d09d71a3293bdu, &H593c2626705f9c56u, &H6f8b2fb00c77836cu, &H0b6dfb9c0f956447u, &H4724bd4189bd5eacu, &H58edec91ec2cb657u, &H2f2967b66737e3edu,
		&Hbd79e0d20082ee74u, &Hecd8590680a3aa11u, &He80e6f4820cc9495u, &H3109058d147fdcddu, &Hbd4b46f0599fd415u, &H6c9e18ac7007c91au, &H03e2cf6bc604ddb0u, &H84db8346b786151cu,
		&He612641865679a63u, &H4fcb7e8f3f60c07eu, &He3be5e330f38f09du, &H5cadf5bfd3072cc5u, &H73d9732fc7c8f7f6u, &H2867e7fddcdd9afau, &Hb281e1fd541501b8u, &H1f225a7ca91a4226u,
		&H3375788de9b06958u, &H0052d6b1641c83aeu, &Hc0678c5dbd23a49au, &Hf840b7ba963646e0u, &Hb650e5a93bc3d898u, &Ha3e51f138ab4cebeu, &Hc66f336c36b10137u, &Hb80b0047445d4184u,
		&Ha60dc059157491e5u, &H87c89837ad68db2fu, &H29babe4598c311fbu, &Hf4296dd6fef3d67au, &H1899e4a65f58660cu, &H5ec05dcff72e7f8fu, &H76707543f4fa1f73u, &H6a06494a791c53a8u,
		&H0487db9d17636892u, &H45a9d2845d3c42b6u, &H0b8a2392ba45a9b2u, &H8e6cac7768d7141eu, &H3207d795430cd926u, &H7f44e6bd49e807b8u, &H5f16206c9c6209a6u, &H36dba887c37a8c0fu,
		&Hc2494954da2c9789u, &Hf2db9baa10b7bd6cu, &H6f92829494e5acc7u, &Hcb772339ba1f17f9u, &Hff2a760414536efbu, &Hfef5138519684abau, &H7eb258665fc25d69u, &Hef2f773ffbd97a61u,
		&Haafb550ffacfd8fau, &H95ba2a53f983cf38u, &Hdd945a747bf26183u, &H94f971119aeef9e4u, &H7a37cd5601aab85du, &Hac62e055c10ab33au, &H577b986b314d6009u, &Hed5a7e85fda0b80bu,
		&H14588f13be847307u, &H596eb2d8ae258fc8u, &H6fca5f8ed9aef3bbu, &H25de7bb9480d5854u, &Haf561aa79a10ae6au, &H1b2ba1518094da04u, &H90fb44d2f05d0842u, &H353a1607ac744a53u,
		&H42889b8997915ce8u, &H69956135febada11u, &H43fab9837e699095u, &H94f967e45e03f4bbu, &H1d1be0eebac278f5u, &H6462d92a69731732u, &H7d7b8f7503cfdcfeu, &H5cda735244c3d43eu,
		&H3a0888136afa64a7u, &H088aaa1845b8fdd0u, &H8aad549e57273d45u, &H36ac54e2f678864bu, &H84576a1bb416a7ddu, &H656d44a2a11c51d5u, &H9f644ae5a4b1b325u, &H873d5d9f0dde1feeu,
		&Ha90cb506d155a7eau, &H09a7f12442d588f2u, &H0c11ed6d538aeb2fu, &H8f1668c8a86da5fau, &Hf96e017d694487bcu, &H37c981dcc395a9acu, &H85bbe253f47b1417u, &H93956d7478ccec8eu,
		&H387ac8d1970027b2u, &H06997b05fcc0319eu, &H441fece3bdf81f03u, &Hd527e81cad7626c3u, &H8a71e223d8d3b074u, &Hf6872d5667844e49u, &Hb428f8ac016561dbu, &He13336d701beba52u,
		&Hecc0024661173473u, &H27f002d7f95d0190u, &H31ec038df7b441f4u, &H7e67047175a15271u, &H0f0062c6e984d386u, &H52c07b78a3e60868u, &Ha7709a56ccdf8a82u, &H88a66076400bb691u,
		&H6acff893d00ea435u, &H0583f6b8c4124d43u, &Hc3727a337a8b704au, &H744f18c0592e4c5cu, &H1162def06f79df73u, &H8addcb5645ac2ba8u, &H6d953e2bd7173692u, &Hc8fa8db6ccdd0437u,
		&H1d9c9892400a22a2u, &H2503beb6d00cab4bu, &H2e44ae64840fd61du, &H5ceaecfed289e5d2u, &H7425a83e872c5f47u, &Hd12f124e28f77719u, &H82bd6b70d99aaa6fu, &H636cc64d1001550bu,
		&H3c47f7e05401aa4eu, &H65acfaec34810a71u, &H7f1839a741a14d0du, &H1ede48111209a050u, &H934aed0aab460432u, &Hf81da84d5617853fu, &H36251260ab9d668eu, &Hc1d72b7c6b426019u,
		&Hb24cf65b8612f81fu, &Hdee033f26797b627u, &H169840ef017da3b1u, &H8e1f289560ee864eu, &Hf1a6f2bab92a27e2u, &Hae10af696774b1dbu, &Hacca6da1e0a8ef29u, &H17fd090a58d32af3u,
		&Hddfc4b4cef07f5b0u, &H4abdaf101564f98eu, &H9d6d1ad41abe37f1u, &H84c86189216dc5edu, &H32fd3cf5b4e49bb4u, &H3fbc8c33221dc2a1u, &H0fabaf3feaa5334au, &H29cb4d87f2a7400eu,
		&H743e20e9ef511012u, &H914da9246b255416u, &H1ad089b6c2f7548eu, &Ha184ac2473b529b1u, &Hc9e5d72d90a2741eu, &H7e2fa67c7a658892u, &Hddbb901b98feeab7u, &H552a74227f3ea565u,
		&Hd53a88958f87275fu, &H8a892abaf368f137u, &H2d2b7569b0432d85u, &H9c3b29620e29fc73u, &H8349f3ba91b47b8fu, &H241c70a936219a73u, &Hed238cd383aa0110u, &Hf4363804324a40aau,
		&Hb143c6053edcd0d5u, &Hdd94b7868e94050au, &Hca7cf2b4191c8326u, &Hfd1c2f611f63a3f0u, &Hbc633b39673c8cecu, &Hd5be0503e085d813u, &H4b2d8644d8a74e18u, &Hddf8e7d60ed1219eu,
		&Hcabb90e5c942b503u, &H3d6a751f3b936243u, &H0cc512670a783ad4u, &H27fb2b80668b24c5u, &Hb1f9f660802dedf6u, &H5e7873f8a0396973u, &Hdb0b487b6423e1e8u, &H91ce1a9a3d2cda62u,
		&H7641a140cc7810fbu, &Ha9e904c87fcb0a9du, &H546345fa9fbdcd44u, &Ha97c177947ad4095u, &H49ed8eabcccc485du, &H5c68f256bfff5a74u, &H73832eec6fff3111u, &Hc831fd53c5ff7eabu,
		&Hba3e7ca8b77f5e55u, &H28ce1bd2e55f35ebu, &H7980d163cf5b81b3u, &Hd7e105bcc332621fu, &H8dd9472bf3fefaa7u, &Hb14f98f6f0feb951u, &H6ed1bf9a569f33d3u, &H0a862f80ec4700c8u,
		&Hcd27bb612758c0fau, &H8038d51cb897789cu, &He0470a63e6bd56c3u, &H1858ccfce06cac74u, &H0f37801e0c43ebc8u, &Hd30560258f54e6bau, &H47c6b82ef32a2069u, &H4cdc331d57fa5441u,
		&He0133fe4adf8e952u, &H58180fddd97723a6u, &H570f09eaa7ea7648u
	} as UInt64[const 651]

	const shift_powers = {
		0, 3, 6, 9, 13, 16, 19, 23, 26, 29,
		33, 36, 39, 43, 46, 49, 53, 56, 59
	} as Int64[const 19]

	const pow10_f64 = {
		1.0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
		1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
	} as Float64[const 23]

	const pow10_f32 = {
		1.0 as Float32, 1e1 as Float32, 1e2 as Float32, 1e3 as Float32, 1e4 as Float32,
		1e5 as Float32, 1e6 as Float32, 1e7 as Float32, 1e8 as Float32, 1e9 as Float32, 1e10 as Float32
	} as Float32[const 11]

	' What parse_float takes as a number: as std::from_chars does, or only as
	' JSON spells one, so that JSON need not be read twice
	class CharsSpelling
	endclass

	class JsonSpelling
	endclass

	unsafe function load_u8( from as Handle, index as Int64 ) as UInt8
		return std.sys.view( UInt8, std.sys.offset( from, index ), 1 )[0]
	endfunction

	unsafe function load_u64( from as Handle, index as Int64 ) as UInt64
		return std.bit_cast( UInt64, std.simd.UInt8x8( std.sys.view( UInt8, std.sys.offset( from, index ), 8 ), 0 ) )
	endfunction

	private function read_u32( readonly v as UInt8[] ) as UInt32
		return ( v[0] as UInt32 ) | ( ( v[1] as UInt32 ) << 8 ) | ( ( v[2] as UInt32 ) << 16 ) | ( ( v[3] as UInt32 ) << 24 )
	endfunction

	unsafe function load_u32( from as Handle, index as Int64 ) as UInt32
		return std.optimization.inline( read_u32( std.sys.view( UInt8, std.sys.offset( from, index ), 4 ) ) )
	endfunction

	function is_eight_digits( val as UInt64 ) as Boolean
		return ( ( val.add_wrapped( &H4646464646464646u ) | val.sub_wrapped( &H3030303030303030u ) ) & &H8080808080808080u ) = 0u
	endfunction

	function parse_eight_digits( val as UInt64 ) as UInt64
		const mask = &H000000ff000000ffu
		const mul1 = &H000f424000000064u
		const mul2 = &H0000271000000001u
		var v = val.sub_wrapped( &H3030303030303030u )
		v = v.mul_wrapped( 10u ).add_wrapped( v >> 8 )
		return ( ( v & mask ).mul_wrapped( mul1 ).add_wrapped( ( ( v >> 16 ) & mask ).mul_wrapped( mul2 ) ) ) >> 32
	endfunction

	function is_four_digits( val as UInt32 ) as Boolean
		return ( ( val.add_wrapped( &H46464646u as UInt32 ) | val.sub_wrapped( &H30303030u as UInt32 ) ) & ( &H80808080u as UInt32 ) ) = ( 0 as UInt32 )
	endfunction

	function parse_four_digits( val as UInt32 ) as UInt64
		var v = val.sub_wrapped( &H30303030u as UInt32 )
		v = v.mul_wrapped( 10 as UInt32 ).add_wrapped( v >> 8 )
		return ( ( ( v & ( &H00ff00ffu as UInt32 ) ).mul_wrapped( &H00640001u as UInt32 ) >> 16 ) & ( &Hffffu as UInt32 ) ) as UInt64
	endfunction

	function binary_power( exponent as Int64 ) as Int64
		return ( ( 217706 * exponent ) >> 16 ) + 63
	endfunction

	' Convert (-1 if negative else 1) * sig * 10**exponent to IEEE-754 bits
	' (Mushtak & Lemire, arXiv:2212.06644 — fallback-free for all uint64_t sig)
	' Generic over Float64/Float32 so all format constants fold at compile time
	function eisellemire( T as Type const, negative as Boolean, exponent as Int64, sig as UInt64 ) as UInt64 where T is Float64 or T is Float32
		var mantissa_bits = 52
		var exp_bias = 1023
		var inf_power = &H7ff
		var sign_bit = 63
		var min_pow10 = -342
		var max_pow10 = 308
		var min_even = -4
		var max_even = 23
		if T is Float32 then
			mantissa_bits = 23
			exp_bias = 127
			inf_power = &Hff
			sign_bit = 31
			min_pow10 = -64
			max_pow10 = 38
			min_even = -17
			max_even = 10
		endif

		var mantissa = 0u
		var power2 = 0
		if sig = 0u or exponent < min_pow10 then
			' Zero (sign applied while packing)
		elseif exponent > max_pow10 then
			power2 = inf_power
		else
			var leading_zeros = sig.count_leading_zeros( ) as Int64
			var normalized_digits = sig.shl_wrapped( leading_zeros )
			var idx = exponent + 342
			var prod = ( normalized_digits as UInt128 ) * ( std.__from_chars_fp.pow5_hi[idx] as UInt128 )
			var prod_hi = ( prod >> 64 ) as UInt64
			var precision_mask = UInt64.Max >> ( mantissa_bits + 3 )
			if ( prod_hi & precision_mask ) = precision_mask then
				var second = ( normalized_digits as UInt128 ) * ( std.__from_chars_fp.pow5_lo[idx] as UInt128 )
				prod = prod.add_wrapped( second >> 64 )
				prod_hi = ( prod >> 64 ) as UInt64
			endif
			var prod_lo = UInt64.from_wrapped( prod )
			var upper_bit = ( prod_hi >> 63 ) as Int64
			var shift = upper_bit + 64 - mantissa_bits - 3

			mantissa = prod_hi.shr_wrapped( shift )
			power2 = std.__from_chars_fp.binary_power( exponent ) + upper_bit - leading_zeros + exp_bias

			if power2 <= 0 then
				if -power2 + 1 >= 64 then
					mantissa = 0u
					power2 = 0
				else
					mantissa = mantissa.shr_wrapped( -power2 + 1 )
					mantissa += mantissa & 1u
					mantissa = mantissa >> 1
					if mantissa < ( 1u << mantissa_bits ) then
						power2 = 0
					else
						power2 = 1
					endif
				endif
			else
				if prod_lo <= 1u and exponent >= min_even and exponent <= max_even and ( mantissa & 3u ) = 1u and mantissa.shl_wrapped( shift ) = prod_hi then
					mantissa = mantissa & ( !1u )
				endif
				mantissa += mantissa & 1u
				mantissa = mantissa >> 1
				if mantissa >= ( 2u << mantissa_bits ) then
					mantissa = 1u << mantissa_bits
					power2 += 1
				endif
				mantissa = mantissa & ( ( 1u << mantissa_bits ) - 1u )
				if power2 >= inf_power then
					mantissa = 0u
					power2 = inf_power
				endif
			endif
		endif

		var sign_bits = 0u
		if negative then
			sign_bits = 1u << sign_bit
		endif
		return mantissa | ( ( power2 as UInt64 ) << mantissa_bits ) | sign_bits
	endfunction

	' Simple Decimal Conversion fallback for rare >19-digit truncated ties
	class DecimalSeq
		var digits as UInt8[const 768]
		var digit_count = 0
		var decimal_point = 0
		var truncated = false

		function DecimalSeq( )
		endfunction

		function trim( )
			while digit_count <> 0 and digits[digit_count - 1] = ( 0 as UInt8 )
				digit_count -= 1
			wend
			if digit_count = 0 then
				decimal_point = 0
			endif
		endfunction

		function shift_left( shift as Int64 )
			if digit_count = 0 or shift = 0 then
				return
			endif
			var result as UInt8[const 787]
			var write = 787
			var read = digit_count
			var carry = 0u
			var factor = 1u << shift
			while read <> 0
				read -= 1
				var value = ( digits[read] as UInt64 ) * factor + carry
				write -= 1
				result[write] = ( value % 10u ) as UInt8
				carry = value / 10u
			wend
			while carry <> 0u
				write -= 1
				result[write] = ( carry % 10u ) as UInt8
				carry = carry / 10u
			wend

			var result_count = 787 - write
			var growth = result_count - digit_count
			decimal_point += growth

			var stored_count = result_count
			if stored_count > 768 then
				stored_count = 768
			endif
			var n = 0
			while n < stored_count
				digits[n] = result[write + n]
				n += 1
			wend
			while n < result_count
				if result[write + n] <> ( 0 as UInt8 ) then
					truncated = true
				endif
				n += 1
			wend
			digit_count = stored_count
			trim( )
		endfunction

		function shift_right( shift as Int64 )
			if digit_count = 0 or shift = 0 then
				return
			endif
			var read = 0
			var write = 0
			var value = 0u
			while ( value >> shift ) = 0u
				if read < digit_count then
					value = value * 10u + ( digits[read] as UInt64 )
					read += 1
				elseif value = 0u then
					return
				else
					repeat
						value = value * 10u
						read += 1
					until ( value >> shift ) <> 0u
					break
				endif
			wend

			decimal_point -= ( read - 1 )
			if decimal_point < -2047 then
				digit_count = 0
				decimal_point = 0
				truncated = false
				return
			endif

			var mask = ( 1u << shift ) - 1u
			while read < digit_count
				var digit = ( value >> shift ) as UInt8
				value = 10u * ( value & mask ) + ( digits[read] as UInt64 )
				read += 1
				digits[write] = digit
				write += 1
			wend
			while value <> 0u
				var digit = ( value >> shift ) as UInt8
				value = 10u * ( value & mask )
				if write < 768 then
					digits[write] = digit
					write += 1
				elseif digit <> ( 0 as UInt8 ) then
					truncated = true
				endif
			wend
			digit_count = write
			trim( )
		endfunction

		function round_value( ) as UInt64
			if digit_count = 0 or decimal_point < 0 then
				return 0u
			endif
			if decimal_point >= 19 then
				return UInt64.Max
			endif
			var result = 0u
			var n = 0
			while n < decimal_point
				result = result * 10u
				if n < digit_count then
					result += digits[n] as UInt64
				endif
				n += 1
			wend
			var round_up = false
			if decimal_point < digit_count then
				var d = digits[decimal_point] as Int64
				round_up = d >= 5
				if d = 5 and decimal_point + 1 = digit_count then
					var prev_odd = decimal_point <> 0 and ( ( digits[decimal_point - 1] & ( 1 as UInt8 ) ) <> ( 0 as UInt8 ) )
					round_up = truncated or prev_odd
				endif
			endif
			if round_up then
				result += 1u
			endif
			return result
		endfunction
	endclass

	function shift_amount( decimal_places as Int64 ) as Int64
		var places = decimal_places
		if places < 0 then
			places = -places
		endif
		if places < 19 then
			return std.__from_chars_fp.shift_powers[places]
		endif
		return 60
	endfunction

	function pack_bits( negative as Boolean, mantissa as UInt64, power2 as Int64, mantissa_bits as Int64, sign_bit as Int64 ) as UInt64
		var sign_bits = 0u
		if negative then
			sign_bits = 1u << sign_bit
		endif
		return mantissa | ( ( power2 as UInt64 ) << mantissa_bits ) | sign_bits
	endfunction

	function round_decimal_bits( decimal as std.__from_chars_fp.DecimalSeq mutable, negative as Boolean, mantissa_bits as Int64, exp_bias as Int64, inf_power as Int64, sign_bit as Int64, min_dp as Int64, max_dp as Int64 ) as UInt64
		if decimal.digit_count = 0 then
			return std.__from_chars_fp.pack_bits( negative, 0u, 0, mantissa_bits, sign_bit )
		endif
		if decimal.decimal_point < min_dp then
			return std.__from_chars_fp.pack_bits( negative, 0u, 0, mantissa_bits, sign_bit )
		endif
		if decimal.decimal_point >= max_dp then
			return std.__from_chars_fp.pack_bits( negative, 0u, inf_power, mantissa_bits, sign_bit )
		endif

		var exponent2 = 0
		while decimal.decimal_point > 0
			var shift = std.__from_chars_fp.shift_amount( decimal.decimal_point )
			decimal.shift_right( shift )
			exponent2 += shift
		wend
		while decimal.decimal_point <= 0
			var shift = 0
			if decimal.decimal_point = 0 then
				if decimal.digits[0] >= ( 5 as UInt8 ) then
					break
				endif
				if decimal.digits[0] <= ( 1 as UInt8 ) then
					shift = 2
				else
					shift = 1
				endif
			else
				shift = std.__from_chars_fp.shift_amount( decimal.decimal_point )
			endif
			decimal.shift_left( shift )
			exponent2 -= shift
		wend

		exponent2 -= 1
		var minimum_exponent = 1 - exp_bias
		while exponent2 < minimum_exponent
			var shift = minimum_exponent - exponent2
			if shift > 60 then
				shift = 60
			endif
			decimal.shift_right( shift )
			exponent2 += shift
		wend

		if exponent2 - minimum_exponent + 1 >= inf_power then
			return std.__from_chars_fp.pack_bits( negative, 0u, inf_power, mantissa_bits, sign_bit )
		endif

		decimal.shift_left( mantissa_bits + 1 )
		var mantissa = decimal.round_value( )
		if mantissa >= ( 1u << ( mantissa_bits + 1 ) ) then
			decimal.shift_right( 1 )
			exponent2 += 1
			mantissa = decimal.round_value( )
			if exponent2 - minimum_exponent + 1 >= inf_power then
				return std.__from_chars_fp.pack_bits( negative, 0u, inf_power, mantissa_bits, sign_bit )
			endif
		endif

		var power2 = exponent2 - minimum_exponent + 1
		if mantissa < ( 1u << mantissa_bits ) then
			power2 -= 1
		endif
		mantissa = mantissa & ( ( 1u << mantissa_bits ) - 1u )
		return std.__from_chars_fp.pack_bits( negative, mantissa, power2, mantissa_bits, sign_bit )
	endfunction

	noinline unsafe function parse_exact_bits( raw as Handle, first as Int64, stop as Int64, negative as Boolean, exp_val as Int64, is_f64 as Boolean ) as UInt64
		var decimal as std.__from_chars_fp.DecimalSeq
		var at = first
		if at < stop and std.__from_chars_fp.load_u8( raw, at ) = ( 45 as UInt8 ) then
			at += 1
		endif
		while at < stop and std.__from_chars_fp.load_u8( raw, at ) = ( 48 as UInt8 )
			at += 1
		wend
		var dp = 0
		while at < stop
			var c = std.__from_chars_fp.load_u8( raw, at ) as Int64
			if c < 48 or c > 57 then
				break
			endif
			var d = ( c - 48 ) as UInt8
			if decimal.digit_count < 768 then
				decimal.digits[decimal.digit_count] = d
				decimal.digit_count += 1
			elseif d <> ( 0 as UInt8 ) then
				decimal.truncated = true
			endif
			dp += 1
			at += 1
		wend
		if at < stop and std.__from_chars_fp.load_u8( raw, at ) = ( 46 as UInt8 ) then
			at += 1
			if decimal.digit_count = 0 then
				while at < stop and std.__from_chars_fp.load_u8( raw, at ) = ( 48 as UInt8 )
					dp -= 1
					at += 1
				wend
			endif
			while at < stop
				var c = std.__from_chars_fp.load_u8( raw, at ) as Int64
				if c < 48 or c > 57 then
					break
				endif
				var d = ( c - 48 ) as UInt8
				if decimal.digit_count < 768 then
					decimal.digits[decimal.digit_count] = d
					decimal.digit_count += 1
				elseif d <> ( 0 as UInt8 ) then
					decimal.truncated = true
				endif
				at += 1
			wend
		endif

		if decimal.digit_count = 0 then
			if is_f64 then
				return std.__from_chars_fp.pack_bits( negative, 0u, 0, 52, 63 )
			endif
			return std.__from_chars_fp.pack_bits( negative, 0u, 0, 23, 31 )
		endif

		var total_dp = dp
		if exp_val > 10000 then
			total_dp = 2047
		elseif exp_val < -10000 then
			total_dp = -2047
		else
			total_dp += exp_val
			if total_dp > 2047 then
				total_dp = 2047
			elseif total_dp < -2047 then
				total_dp = -2047
			endif
		endif
		decimal.decimal_point = total_dp
		decimal.trim( )
		if is_f64 then
			return std.__from_chars_fp.round_decimal_bits( decimal, negative, 52, 1023, &H7ff, 63, -324, 310 )
		endif
		return std.__from_chars_fp.round_decimal_bits( decimal, negative, 23, 127, &Hff, 31, -45, 40 )
	endfunction

	function ascii_lower( c as UInt8 ) as Int64
		var v = c as Int64
		if v >= 65 and v <= 90 then
			return v + 32
		endif
		return v
	endfunction

	function is_n_char( c as UInt8 ) as Boolean
		var v = c as Int64
		return ( v >= 48 and v <= 57 ) or ( v >= 65 and v <= 90 ) or ( v >= 97 and v <= 122 ) or v = 95
	endfunction

	noinline unsafe function parse_special( of T )( raw as Handle, size as Int64, start as Int64, at as Int64, negative as Boolean, value as T mutable ) as std.numeric.ParseResult where T is Float64 or T is Float32
		var rem_len = size - at
		if rem_len >= 3 then
			var c0 = std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at ) )
			var c1 = std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 1 ) )
			var c2 = std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 2 ) )
			if c0 = 105 and c1 = 110 and c2 = 102 then
				var end_pos = at + 3
				if rem_len >= 8 then
					if std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 3 ) ) = 105 and std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 4 ) ) = 110 and std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 5 ) ) = 105 and std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 6 ) ) = 116 and std.__from_chars_fp.ascii_lower( std.__from_chars_fp.load_u8( raw, at + 7 ) ) = 121 then
						end_pos = at + 8
					endif
				endif
				if T is Float64 then
					value = std.bit_cast( Float64, std.__from_chars_fp.pack_bits( negative, 0u, &H7ff, 52, 63 ) ) as T
				else
					value = std.bit_cast( Float32, UInt32.from_wrapped( std.__from_chars_fp.pack_bits( negative, 0u, &Hff, 23, 31 ) ) ) as T
				endif
				return std.numeric.ParseResult( end_pos - start, 0 )
			endif
			if c0 = 110 and c1 = 97 and c2 = 110 then
				var end_pos = at + 3
				if end_pos < size and std.__from_chars_fp.load_u8( raw, end_pos ) = ( 40 as UInt8 ) then
					var scan = end_pos + 1
					while scan < size and std.__from_chars_fp.is_n_char( std.__from_chars_fp.load_u8( raw, scan ) )
						scan += 1
					wend
					if scan < size and std.__from_chars_fp.load_u8( raw, scan ) = ( 41 as UInt8 ) then
						end_pos = scan + 1
					endif
				endif
				if T is Float64 then
					value = std.bit_cast( Float64, std.__from_chars_fp.pack_bits( negative, 1u << 51, &H7ff, 52, 63 ) ) as T
				else
					value = std.bit_cast( Float32, UInt32.from_wrapped( std.__from_chars_fp.pack_bits( negative, 1u << 22, &Hff, 23, 31 ) ) ) as T
				endif
				return std.numeric.ParseResult( end_pos - start, 0 )
			endif
		endif
		return std.numeric.ParseResult( 0, 1 )
	endfunction

	' Cold path for inputs with > 19 total mantissa digits (including leading zeros)
	noinline unsafe function finish_long_float( of T )( raw as Handle, start as Int64, stop as Int64, start_digits as Int64, mantissa_end as Int64, negative as Boolean, exp_val as Int64, count as Int64, value as T mutable ) as std.numeric.ParseResult where T is Float64 or T is Float32
		var at = start_digits
		var sig = 0u
		var sig_digits = 0
		var truncated = false
		var exp_adj = 0

		' Integer part
		while at < mantissa_end and std.__from_chars_fp.load_u8( raw, at ) = ( 48 as UInt8 )
			at += 1
		wend
		while at < mantissa_end and sig_digits < 19
			var ch = std.__from_chars_fp.load_u8( raw, at )
			if ch = ( 46 as UInt8 ) then
				break
			endif
			sig = sig * 10u + ( ch.sub_wrapped( 48 as UInt8 ) as UInt64 )
			sig_digits += 1
			at += 1
		wend
		if sig_digits = 19 then
			while at < mantissa_end
				var ch = std.__from_chars_fp.load_u8( raw, at )
				if ch = ( 46 as UInt8 ) then
					break
				endif
				if ch <> ( 48 as UInt8 ) then
					truncated = true
				endif
				if exp_adj < 1000000000 then
					exp_adj += 1
				endif
				at += 1
			wend
		endif

		' Fractional part
		if at < mantissa_end and std.__from_chars_fp.load_u8( raw, at ) = ( 46 as UInt8 ) then
			at += 1
			if sig_digits = 0 then
				while at < mantissa_end and std.__from_chars_fp.load_u8( raw, at ) = ( 48 as UInt8 )
					if exp_adj > -1000000000 then
						exp_adj -= 1
					endif
					at += 1
				wend
			endif
			var frac_start = at
			while at < mantissa_end and sig_digits < 19
				var d = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
				sig = sig * 10u + d
				sig_digits += 1
				at += 1
			wend
			exp_adj -= ( at - frac_start )
			if sig_digits = 19 then
				while at < mantissa_end
					if std.__from_chars_fp.load_u8( raw, at ) <> ( 48 as UInt8 ) then
						truncated = true
					endif
					at += 1
				wend
			endif
		endif

		if sig = 0u then
			if T is Float64 then
				value = std.bit_cast( Float64, std.__from_chars_fp.pack_bits( negative, 0u, 0, 52, 63 ) ) as T
			else
				value = std.bit_cast( Float32, UInt32.from_wrapped( std.__from_chars_fp.pack_bits( negative, 0u, 0, 23, 31 ) ) ) as T
			endif
			return std.numeric.ParseResult( count, 0 )
		endif

		var total_exp = exp_val + exp_adj
		if T is Float64 then
			var bits = std.__from_chars_fp.eisellemire( Float64, negative, total_exp, sig )
			if truncated then
				var upper = std.__from_chars_fp.eisellemire( Float64, negative, total_exp, sig + 1u )
				if bits <> upper then
					bits = std.__from_chars_fp.parse_exact_bits( raw, start, stop, negative, exp_val, true )
				endif
			endif
			var exp_field = ( bits >> 52 ) & &H7ffu
			var mag_bits = bits & &H7fffffffffffffffu
			if exp_field = &H7ffu or mag_bits = 0u then
				return std.numeric.ParseResult( count, 2 )
			endif
			value = std.bit_cast( Float64, bits ) as T
			return std.numeric.ParseResult( count, 0 )
		else
			var bits32 = UInt32.from_wrapped( std.__from_chars_fp.eisellemire( Float32, negative, total_exp, sig ) )
			if truncated then
				var upper32 = UInt32.from_wrapped( std.__from_chars_fp.eisellemire( Float32, negative, total_exp, sig + 1u ) )
				if bits32 <> upper32 then
					bits32 = UInt32.from_wrapped( std.__from_chars_fp.parse_exact_bits( raw, start, stop, negative, exp_val, false ) )
				endif
			endif
			var exp_field = ( bits32 >> 23 ) & ( &Hffu as UInt32 )
			var mag_bits = bits32 & ( &H7fffffffu as UInt32 )
			if exp_field = ( &Hffu as UInt32 ) or mag_bits = ( 0 as UInt32 ) then
				return std.numeric.ParseResult( count, 2 )
			endif
			value = std.bit_cast( Float32, bits32 ) as T
			return std.numeric.ParseResult( count, 0 )
		endif
	endfunction

	' Generic float parser specialized at compile time for Float64 / Float32
	' via `T is Float64`, reading directly from a Handle and returning ParseResult
	unsafe function parse_float( of T, S )( raw as Handle, size as Int64, start as Int64, value as T mutable, _ as S ) as std.numeric.ParseResult where T is Float64 or T is Float32
		if start >= size then
			return std.numeric.ParseResult( 0, 1 )
		endif

		var at = start
		var negative = false
		if std.__from_chars_fp.load_u8( raw, at ) = ( 45 as UInt8 ) then
			negative = true
			at += 1
			if at >= size then
				return std.numeric.ParseResult( 0, 1 )
			endif
		endif

		var start_digits = at
		var sig = 0u

		' Integer part: straight-line peel of first 5 digits, then loop
		var d0 = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
		if d0 <= 9u then
			sig = d0
			at += 1
			var more = at < size
			' In JSON no digit follows a leading 0
			when S is std.__from_chars_fp.JsonSpelling then
				more = more and d0 <> 0u
			endwhen
			if more then
				var d1 = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
				if d1 <= 9u then
					sig = sig.mul_wrapped( 10u ).add_wrapped( d1 )
					at += 1
					if at < size then
						var d2 = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
						if d2 <= 9u then
							sig = sig.mul_wrapped( 10u ).add_wrapped( d2 )
							at += 1
							if at < size then
								var d3 = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
								if d3 <= 9u then
									sig = sig.mul_wrapped( 10u ).add_wrapped( d3 )
									at += 1
									if at < size then
										var d4 = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
										if d4 <= 9u then
											sig = sig.mul_wrapped( 10u ).add_wrapped( d4 )
											at += 1
											while at < size
												var d = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
												if d > 9u then
													break
												endif
												sig = sig.mul_wrapped( 10u ).add_wrapped( d )
												at += 1
											wend
										endif
									endif
								endif
							endif
						endif
					endif
				endif
			endif
		endif
		var digit_count = at - start_digits
		var exp_adj = 0
		when S is std.__from_chars_fp.JsonSpelling then
			if digit_count = 0 then
				return std.numeric.ParseResult( 0, 1 )
			endif
		endwhen

		' Fractional part: 8-digit SWAR, 4-digit SWAR, then scalar tail
		if at < size and std.__from_chars_fp.load_u8( raw, at ) = ( 46 as UInt8 ) then
			at += 1
			var frac_start = at
			var ended = false
			while at + 8 <= size
				var chunk = std.__from_chars_fp.load_u64( raw, at )
				var values = chunk.sub_wrapped( &H3030303030303030u )
				var non_digits = ( chunk.add_wrapped( &H4646464646464646u ) | values ) & &H8080808080808080u
				if non_digits <> 0u then
					' The digits before the first that is not one, moved to the
					' end of the word so that zeros lead them
					var n = ( non_digits.count_trailing_zeros( ) >> 3 ) as Int64
					sig = sig.mul_wrapped( std.numeric.__IntPow10[n] ).add_wrapped( std.numeric.__ParseEightDigitValues( values.shl_wrapped( 56 - 8 * n ) << 8 ) )
					at += n
					ended = true
					break
				endif
				sig = sig.mul_wrapped( 100000000u ).add_wrapped( std.numeric.__ParseEightDigitValues( values ) )
				at += 8
			wend
			if not ended and at + 4 <= size then
				var chunk4 = std.__from_chars_fp.load_u32( raw, at )
				if std.__from_chars_fp.is_four_digits( chunk4 ) then
					sig = sig.mul_wrapped( 10000u ).add_wrapped( std.__from_chars_fp.parse_four_digits( chunk4 ) )
					at += 4
				endif
			endif
			while not ended and at < size
				var d = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as UInt64
				if d > 9u then
					break
				endif
				sig = sig.mul_wrapped( 10u ).add_wrapped( d )
				at += 1
			wend
			exp_adj = frac_start - at
			digit_count -= exp_adj
			when S is std.__from_chars_fp.JsonSpelling then
				if exp_adj = 0 then
					return std.numeric.ParseResult( 0, 1 )
				endif
			endwhen
		endif

		if std.optimization.unlikely( digit_count = 0 ) then
			if at = start_digits then
				return std.__from_chars_fp.parse_special( raw, size, start, at, negative, value )
			endif
			return std.numeric.ParseResult( 0, 1 )
		endif

		var mantissa_end = at

		' Optional exponent [eE][+-]?digits (roll back if no digits follow)
		var exp_val = 0
		if at < size then
			var ec = std.__from_chars_fp.load_u8( raw, at )
			if ec = ( 101 as UInt8 ) or ec = ( 69 as UInt8 ) then
				var saved = at
				at += 1
				var exp_neg = false
				if at < size then
					var sc = std.__from_chars_fp.load_u8( raw, at )
					if sc = ( 45 as UInt8 ) then
						exp_neg = true
						at += 1
					elseif sc = ( 43 as UInt8 ) then
						at += 1
					endif
				endif
				var exp_digits = false
				var exp_acc = 0
				while at < size
					var d = std.__from_chars_fp.load_u8( raw, at ).sub_wrapped( 48 as UInt8 ) as Int64
					if d > 9 then
						break
					endif
					exp_digits = true
					if exp_acc < 1000000000 then
						exp_acc = exp_acc * 10 + d
					endif
					at += 1
				wend
				if exp_digits then
					if exp_neg then
						exp_val = -exp_acc
					else
						exp_val = exp_acc
					endif
				else
					when S is std.__from_chars_fp.JsonSpelling then
						return std.numeric.ParseResult( 0, 1 )
					else
						at = saved
					endwhen
				endif
			endif
		endif

		var count = at - start
		if std.optimization.unlikely( digit_count > 19 ) then
			return std.__from_chars_fp.finish_long_float( raw, start, at, start_digits, mantissa_end, negative, exp_val, count, value )
		endif

		if sig = 0u then
			if T is Float64 then
				value = std.bit_cast( Float64, std.__from_chars_fp.pack_bits( negative, 0u, 0, 52, 63 ) ) as T
			else
				value = std.bit_cast( Float32, UInt32.from_wrapped( std.__from_chars_fp.pack_bits( negative, 0u, 0, 23, 31 ) ) ) as T
			endif
			return std.numeric.ParseResult( count, 0 )
		endif

		var total_exp = exp_val + exp_adj
		if T is Float64 then
			if sig < ( 1u << 53 ) and total_exp >= -22 and total_exp <= 22 then
				var f = sig as Float64
				if total_exp < 0 then
					f = f / std.__from_chars_fp.pow10_f64[-total_exp]
				elseif total_exp > 0 then
					f = f * std.__from_chars_fp.pow10_f64[total_exp]
				endif
				if negative then
					f = -f
				endif
				value = f as T
				return std.numeric.ParseResult( count, 0 )
			endif
			var bits = std.__from_chars_fp.eisellemire( Float64, negative, total_exp, sig )
			var exp_field = ( bits >> 52 ) & &H7ffu
			var mag_bits = bits & &H7fffffffffffffffu
			if exp_field = &H7ffu or mag_bits = 0u then
				return std.numeric.ParseResult( count, 2 )
			endif
			value = std.bit_cast( Float64, bits ) as T
			return std.numeric.ParseResult( count, 0 )
		else
			if sig < ( 1u << 24 ) and total_exp >= -10 and total_exp <= 10 then
				var f = sig as Float32
				if total_exp < 0 then
					f = f / std.__from_chars_fp.pow10_f32[-total_exp]
				elseif total_exp > 0 then
					f = f * std.__from_chars_fp.pow10_f32[total_exp]
				endif
				if negative then
					f = -f
				endif
				value = f as T
				return std.numeric.ParseResult( count, 0 )
			endif
			var bits32 = UInt32.from_wrapped( std.__from_chars_fp.eisellemire( Float32, negative, total_exp, sig ) )
			var exp_field = ( bits32 >> 23 ) & ( &Hffu as UInt32 )
			var mag_bits = bits32 & ( &H7fffffffu as UInt32 )
			if exp_field = ( &Hffu as UInt32 ) or mag_bits = ( 0 as UInt32 ) then
				return std.numeric.ParseResult( count, 2 )
			endif
			value = std.bit_cast( Float32, bits32 ) as T
			return std.numeric.ParseResult( count, 0 )
		endif
	endfunction
endnamespace
