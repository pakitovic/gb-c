# docboy's test ROMs: the oam_bug suite in the phase 5 held-out
# (docs/research/phase-5.md, "ROM test lists"; docs/ROADMAP.md, phase 5
# gate), and the joypad, STOP and timer tests of phase 6, at the end.
#
# docboy publishes its test ROMs in its repository with no sources and no
# release archive, so they are fetched file by file at a pinned commit, one
# SHA-256 each, as GBEmulatorShootout's are (sources.cmake;
# docs/research/phase-4.md, D5). The pin is the commit the phase 5 dossier
# read. Only the ROMs a test uses are fetched.
#
# The six *_noisy ROMs are left out: they are not deterministic on hardware
# (docs/ROADMAP.md). They are
#   oam_bug_ld_hl_a_round3_fe5{b,d,e}_noisy, oam_bug_ld_hli_a_round3_fe5{b,d,e}_noisy
#
# Result: docboy's tests/config/dmg.json, "oam_bug", gives every one of
# these ROMs the same memory expectation: $FFF0 (65520) holds 1 on a pass
# and 2 on a fail; any other value is still running. docboy checks it at
# VBlank about every 1.4 frames, for at most 100,000,000 clocks, 1,424
# frames (tests/testutils/testutils/runners.h, DEFAULT_CHECK_INTERVAL,
# DEFAULT_MAX_DURATION): that is the budget here, data, not logic. gb-c's
# post-boot $FFF0 is $88, neither value (power-on HRAM, phase-4.md, D6).
#
# Boot ROM: none. docboy's test runner loads one only when built with
# ENABLE_BOOTROM, which is OFF by default (CMakeLists.txt; runners.h,
# BOOT_DURATION): by default its tests start from the post-boot state, as
# gb-c does without a boot ROM.
#
# Run at closing (docs/research/phase-5.md, D5, fifth step, "Held-out
# run"): 161 passed on the first run; SameBoy's mode 2 edge cases (M5)
# brought 81 more, as SameBoy passes them; the twenty SameBoy also fails
# are below.
#
# PHASE 5, held-out: disabled until phase 5 closes (GB_RUN_HELD_OUT=ON).

# <ROM name> <SHA-256> pairs, under tests/roms/dmg/docboy/oam_bug/.
set(gb_docboy_oam_bug_roms
  oam_bug_bounds_lower_round_a1 2d563f97b4d3f696b8ed0e62c85df2d0cc5c0a101985c2280f790014f056a3f6
  oam_bug_bounds_lower_round_a2 3af25dfd097125d818c7c3099c1c639dd3157bbb2390612a5efa8159e6b20fc0
  oam_bug_bounds_lower_round_b1 feaa199af3185ad81476971efc43aec879a3b7e9a530244e587ef52d56f89c41
  oam_bug_bounds_lower_round_b2 7be156419ed7261afa08dab6f9fd992b89ad7d32afec6b67e3518a04d2bcc2dc
  oam_bug_bounds_upper_round_a1 521395a3abba3bdfff2effe2c1b6ebbcc774cac46a91ef71685cea13f1f646f0
  oam_bug_bounds_upper_round_a2 0db36edecb179f123f2cf00adeabf51b3738ad31c940ab514ae23f18b75ca6f0
  oam_bug_bounds_upper_round_b1 f4ff10c670b3dcba26692f24ff4a1ff34a050d4653706915a9575d9042f8c379
  oam_bug_bounds_upper_round_b2 a2c34cf0673816f9b993da96122a9b921b5f0df53c6958e00c043a7571f8f881
  oam_bug_dma 2c86cce7a8b466fc62a649aeef5cc5d8fe9881df8ad03b06ce1205ac6aedb224
  oam_bug_inc_round0 a07ec3aadafddba451b4bb699b3fb690eabc0fce348c7d1e62b61e360a10e67d
  oam_bug_inc_round1 28f57e019b48800bf6a766f17452ac038c0bf4bd378238320b033a186f40c7e1
  oam_bug_inc_round2 46b0a15f6bd57c7d3fe295be33c15026ede3b16e6214ed65bac2a07cd912f609
  oam_bug_inc_round3 052b5c44769f6b2e16dce4cab4099da4e9f02afc19ac9e9f35b57df616d48fec
  oam_bug_inc_round4 b0410cd3482f0e88c826c95b56af0ba2b0559d01f24e9f94e3f5ae9982d0566c
  oam_bug_inc_round5 534219d3954b2d54c6bd5e6dabf4161f95bfad5b5230a760616aeed73aed95a3
  oam_bug_inc_round6 f15b078c662131b2a6789f575b0a3a8d4caa4ef4b522199e1b6a0c58fc498e09
  oam_bug_inc_round7 680ac8bd9d72a2de1e8419b0d4f3b4b1e6812ea88a9f7681989f64f10a88e28f
  oam_bug_inc_round8 0821c659f3f7936981f3167990c7e03fbc63417354fb48de0dc454786fc3d142
  oam_bug_inc_round9 098bdbb8ffe664d0c5626d429774e861c114f5a1fec50c9f0f89cc3ae69b5193
  oam_bug_inc_round10 e5e07ba9e359ceaa46a3e57f5a4b6d43df89d2d5734e0b27c309ae60cae8b6bb
  oam_bug_inc_round11 d421e86898f7c1dcba4f378931875e0a6294780e5040f7df3fc231458f45b73c
  oam_bug_inc_round12 44cecb9fe25dd958891f1fc31f174be9546042f7ee2886bfcc8c54af9f28b08c
  oam_bug_inc_round13 57bf5bdb631c0c65216cf8214e1f12f2341e555ffaca3cc7c7b9a72070f8dad9
  oam_bug_inc_round14 096dad409ecc2577a99fb55869e21153274de410a666bdd6dd84a10a8ddcace7
  oam_bug_inc_round15 9ae13764dedb6779816a58535867bf3e2027d25a1ff11afa82d4c969a25ddb90
  oam_bug_inc_round16 63cda90591ef67464344788897b986948e3fc69a5eabf4f7fde015e87bf2a936
  oam_bug_inc_round17 8d65f4e553755f7c38abe0f730cb47c01924f14b18d62f692b77870e92de2bdf
  oam_bug_inc_round18 eee60b4d5804c23628fc6823fed3545214791eedd25dffc9633c2ca75fc93253
  oam_bug_inc_round19 715c91ca243b9e17444f1d4544c80051c799e1b338d41e5789fb410987d8c0d3
  oam_bug_inc_round20 306a692fbc5453a7915c6e75d57c4afb47047faf4a1c20908046776ee08a51ed
  oam_bug_inc_round21 03ea132386bc00927efb94bb9f1140dcfac65a4a5f407b806a0bd20fad50a12a
  oam_bug_inc_round22 f4b4c20146ff425f6f2d390dc03b9ea78d4f77a37ef625b47904e61fff6a6233
  oam_bug_inc_round23 2f1aaedc9b5e98267ce42c621d9c4790cf3fbb9e36c8fc0aad88401b025c4a80
  oam_bug_inc_round24 a697263572992a850379720d59daa92238a4cb029d1a831372f4e27836ad25ac
  oam_bug_ld_a_hli_round0 7e23c3d16bb588b8146ca021988ae525ab2e147b74fc31d72167cfd68fd95027
  oam_bug_ld_a_hli_round1 14a8214d77df219f537662c5238e50000aab67e3ce3873bb9c2be953ef8d86ab
  oam_bug_ld_a_hli_round2 b39241ac29fbee6bed712e4b1bd800ea285f7aa34e8461b92624e80e366e8dfa
  oam_bug_ld_a_hli_round3 87be132fb8943b5d46c95dbb4d74f69aae79e2ffcfd702bf068ceef96d3d3b6d
  oam_bug_ld_a_hli_round4 c4b4851a520d88275b00d40098a4287b0fa840f3164082ed24b665d6c0e3d4ac
  oam_bug_ld_a_hli_round5 d975e7795b69c899cb9c06e2135839d89c462c59124f2fc1ea3dab51b128ac34
  oam_bug_ld_a_hli_round6 d1de0863af4760ab56cf8ceaaab93937deff702e0e622d7ede9617190eeaf228
  oam_bug_ld_a_hli_round7 4869fa1f8e77c0003571fa8399227e3fc28a18bc187ccee2d0575effcc9edff9
  oam_bug_ld_a_hli_round8 286421bef2a1c758c50ac182b11e3f43d80c8e625167005bce0192db8ac5d5cd
  oam_bug_ld_a_hli_round9 2dbe02e4b2a92c63cb0e94cb7efc43432b1909a83a3e40315dc185e0e1668445
  oam_bug_ld_a_hli_round10 4e8f230d7e495231f3d9691563e45f4a76af433c2339a1fdc6fcf53359f788ba
  oam_bug_ld_a_hli_round11 a039249dc7610af291c9eace698ef0040cebb40d1dad69d750372a29daf208ef
  oam_bug_ld_a_hli_round12 baf8739a85a25e1dd3ade652a7a145f2e2b3b334ba61a169a5b8fc5d2686bdab
  oam_bug_ld_a_hli_round13 6428bb70f591067a1c98f22e98725dd55b7a1710050cbc23bcdb91b277011470
  oam_bug_ld_a_hli_round14 af886eea2102d11ba22c1f1497860f27aded20ecba9b40059f7f8b84b69908ff
  oam_bug_ld_a_hli_round15 a32ee63bade49adc4d18f2285676a4b45af3be80a8dba8ab8776beaf297fbc75
  oam_bug_ld_a_hli_round16 790edcdd1fac6e52c847d14da3300b26e6d3461553c530696cc6921b5c359a91
  oam_bug_ld_a_hli_round17 d56702e9641b1fd4893f9df81fad51ba08a1d28de045ae781370f43c6ceba443
  oam_bug_ld_a_hli_round18 09ebcf6063c1ec07c09a14614be69d4685b2de682b5989a68421563184171a80
  oam_bug_ld_a_hli_round19 b7b7367d64938a649e4cf12b8cce82a94a57cc2cbe08e3aacdf3eac61a3cfa36
  oam_bug_ld_a_hli_round20 bd0a735e8fa49e7bd48994b101f80d7540d32fe5c173dab5274d3cd1e016360a
  oam_bug_ld_a_hli_round21 ddb7048a231f9580be56811b1271b86b2b259942c4be050012d6d9f0c0953b3b
  oam_bug_ld_a_hli_round22 9a6f0b305c825d4e25109da75cec100a4942389917e0cb427ee374a13e516886
  oam_bug_ld_a_hli_round23 ee28866feb6b1990ba61448243afdb7436d385a120eff4452c9dcb6fcad27065
  oam_bug_ld_a_hli_round23_fe40 49828a8b7e85c8f333918e0c26e4b9795e00cc8433d943e9b7cb7d795d95bbe4
  oam_bug_ld_a_hli_round23_fe41 c8e07d6d2b3dcc948aeb3cc4ed4b64bae29da598fc72b2281cbbf9d3726235d4
  oam_bug_ld_a_hli_round23_fe42 bfe26e01e86f981d3cbddf13c161b38df2d0edaef0a74252b3acbf9ba1051bd7
  oam_bug_ld_a_hli_round23_fe43 b15f564bf3f08a26dbd839bed27531a27f17104b45fef2bb35b7c7bf29128c19
  oam_bug_ld_a_hli_round23_fe44 35c960b15e715c3641e7189b2373f8a210a73dfb4e97fa80b41f206ba84cb55e
  oam_bug_ld_a_hli_round23_fe45 d0d36b094a97497356f5a118f06564a80c0be6c6b42eca2b61476fdf689b5abe
  oam_bug_ld_a_hli_round23_fe46 d4c192708dd9517641a68fcea724cdfb1f5e7aa96bea97169b40280d3c20306d
  oam_bug_ld_a_hli_round23_fe47 9d979837fb23ea7ab514fc3cfc09f12010d62daeb8685f29724193a76c8be569
  oam_bug_ld_a_hli_round23_fe48 1f873224974867ed2cd98e8fa2dbbeaa1bf8e46ea98def724cffe8523aaa60e5
  oam_bug_ld_a_hli_round24 e51c31f8c4a00406aecacac385556c25fa3c7d4fa253cc622399b2b5730ffea6
  oam_bug_ld_a_hl_round0 9f08e924291d168ee09e06454608e60f99b598b36c01e9791306a36cdc95d243
  oam_bug_ld_a_hl_round1 a03a258374ba8af3cce5c9c3f203c65c684fbda4a256ed012d71952ca2449fba
  oam_bug_ld_a_hl_round2 175b6923fed44103f4dded33e22c13add8d153c5191d65ad54b5a63bcee6c244
  oam_bug_ld_a_hl_round3 cb4675e04880f115d110b81874eba92fcfcddccc2ee19baac05b55ff31885deb
  oam_bug_ld_a_hl_round4 5219d7b0e9aaf8bb1ca6449a6d5bdd8594f808de490d356db4e019e37459f86f
  oam_bug_ld_a_hl_round5 06c4c76f316c335d6b8041c730fe5bef00ad6c5f3403927eb5c9fea61f2c3502
  oam_bug_ld_a_hl_round6 5a3272238baf6691c6c4b6340d182f54f45ed52ae11e922803ffa5a61c8d73d9
  oam_bug_ld_a_hl_round7 88f5b6cbd3ef52ee4598331941886131438fa6696d97376c72cbb555bc06d10e
  oam_bug_ld_a_hl_round8 1bf3f9e0239cbaf94a30d99631d1e1165545fc2a3b6d7dc9d5764238a8565d0b
  oam_bug_ld_a_hl_round9 be2b11c192f00f6447aab347fd7f279647c6f37e17b6c6b8e52e3c1467b38d06
  oam_bug_ld_a_hl_round10 f7f8494bb6243265f83ac39c4e1ad3b10cd4374e2e4fdfc27749643fe490c9b4
  oam_bug_ld_a_hl_round11 51dbbda21373fb0dd4b3fd61d470e13ee568efe416a6828a7a6bf0b91a041349
  oam_bug_ld_a_hl_round12 d92f0677191d259a18155b2fa7b09ca7193196a8cea249f64617c5f725173bb3
  oam_bug_ld_a_hl_round13 cc61b6100370fe90e596dfae37d2b38e010180ec605b492383157af25960178c
  oam_bug_ld_a_hl_round14 162a0897472ad59dce2142669564945c4f2700b21c9d812f44b209d7d40c3b7c
  oam_bug_ld_a_hl_round15 5ce924ac05570c557463c73dd7385ff172f0ece294ba8c0db014720984f0a710
  oam_bug_ld_a_hl_round16 48fa3a304e29d230f3caaf6b39b00f94b746c720a4c17fb58341ce2a66f550b3
  oam_bug_ld_a_hl_round17 f5dd83d9de5f97ef734c344bb6fe8d4e0a6de74808a2d85a549091ea1878b4f7
  oam_bug_ld_a_hl_round18 4102cacca2732e6ba167253a8544331ac9ecf03991ca6339db441e77a0399b54
  oam_bug_ld_a_hl_round19 d3357e2ddbf88ffbd9ae91ce5a63e0a9589ec8e59252e31e46d80352cb797165
  oam_bug_ld_a_hl_round20 7956c6ae0950cf7e59054892e5c73c45b52b0c920962260b407bc9e2c34ddf2e
  oam_bug_ld_a_hl_round21 f39915c953dfbe73e36dc26bbd39f1f36333b847105da4cc0879ba459f98394b
  oam_bug_ld_a_hl_round22 9730fcf6e126b5049c13e940f41fc750a5b8696ec925815e84c71ab1e4edbcc0
  oam_bug_ld_a_hl_round23 def441669c80e6a6d7669d378c674c83a79b466c2c540d9c8422e39e823b9d19
  oam_bug_ld_a_hl_round23_fe40 4a033cb3ba8435867d9d5c74efef30f61c462fac51792316a2b22132a4a92e36
  oam_bug_ld_a_hl_round23_fe41 adc187a87d9a3817b7392ccc751e5f12c62233047aace5b10c30183046a697c7
  oam_bug_ld_a_hl_round23_fe42 6a5228a44c99b9e1f8592184030cc1b4c372c01f9170dd8ee28a4f9bfe20eaa4
  oam_bug_ld_a_hl_round23_fe43 6aa8387cc84243d77d907e5ca7c0a332db421c9b2e7a182e0b64a6f36239c53a
  oam_bug_ld_a_hl_round23_fe44 0a4b9f7bd30402a40febc6641b560415ad09204e1507080b0cd3dce4df76ca58
  oam_bug_ld_a_hl_round23_fe45 7b8770834d862ab2782f63e3f21aaaa156e2cfa42916fc2f15a361772bf28d1c
  oam_bug_ld_a_hl_round23_fe46 762d0abe21a3e8983e5d8fada82fde5225c81b8816005ba4fca3a2e8dc80c77b
  oam_bug_ld_a_hl_round23_fe47 a09923f20fcada105391d734c647b74b85463b1c4083696cb585939ab45d8c50
  oam_bug_ld_a_hl_round23_fe48 abaa2bd16157790148449040fcf6967a509a84c7282be1b72419e430fe8f64e8
  oam_bug_ld_a_hl_round24 9ce656f042c793230f8ceaad02fab98162347b2846a735f6e55a2510a71b2f23
  oam_bug_ld_hli_a_round0 2d76993cff2b8f21f1cd610ba04e1c3a262a2fea77aef73b848783883049ec80
  oam_bug_ld_hli_a_round1 11534c07ad715ebad5d4413dac4d8b56ddf28f93e80651f40a3bd2749110449f
  oam_bug_ld_hli_a_round2 97202a85281841d0d44962ff3e535d943d1ae926d96bae2c646c80049ea14cb5
  oam_bug_ld_hli_a_round3 0ba3313a0471b80e697e187f1fd41e53b9a56da824041b0e512b9931af796b4a
  oam_bug_ld_hli_a_round3_fe5a f894c5a79cbdb4d8281065b07eb554542eab699be91d2945f5f74dddc1ff94c5
  oam_bug_ld_hli_a_round3_fe5c 30c0b4d40ce991b3f7ef89d06270778406f54182be293fd4db168fb688b7b290
  oam_bug_ld_hli_a_round3_fe5f ec0fa1fb5422986ec0c8f2251d7eab0f96e92d812a91f1b75b3e7e18c6ab08f1
  oam_bug_ld_hli_a_round3_fe58 71d3bbcec7776381e403665e1cf60202128e0776fb24926268a885fc8a676998
  oam_bug_ld_hli_a_round3_fe59 bd2f0948577e49bc612085699d92d1c932d8e74b8f12c1ad3bd5a614572abbf3
  oam_bug_ld_hli_a_round4 cf07115f69fdccb6f896a808d7adbcffdd1a5eb25878e0142923403d4c78f2ee
  oam_bug_ld_hli_a_round5 0477eccc6aa16f688e29afa270bab9cb1103d37b92c67dd2408886a598ecea05
  oam_bug_ld_hli_a_round6 d404001bbf2242d79fa0d1542ed3be3dd522f551c206f59ec92cee247376d96e
  oam_bug_ld_hli_a_round7 2f5d51453a3514db631df64d2bda929b0c9a4bf0e904e0c9e4b2dd87e1e3994e
  oam_bug_ld_hli_a_round8 916ba534c6af4e9b50e1a115e59383b22ca92d61273246cb84f617142d2df35f
  oam_bug_ld_hli_a_round9 2205345f96b7b912c4e289d4c2affed95383cb288deff05a3a02e71e78f372f8
  oam_bug_ld_hli_a_round10 de1d757c12c01b57f356ccb7f1c164d798fdbd236f3dd8c2e42d18f05d96d8d8
  oam_bug_ld_hli_a_round11 944dc8cc5df09acfaea43566333f370809857c7a7f69d96687b76a9b751eb7d5
  oam_bug_ld_hli_a_round12 e302e50d7516e4fedb5939474aa24fa3264295cf5ea20cc8367ccd7be63dbbc3
  oam_bug_ld_hli_a_round13 9f121b6a17912ff926413ad9f5f9b333ad5621f910b284febb1cbceb599ddb9f
  oam_bug_ld_hli_a_round14 8711c5162a9a102ebdb65952f10ffeda8532c782b9a9f3050d346123d8b838ec
  oam_bug_ld_hli_a_round15 e2709153e37184f014980e99374e11b9fcb3c19ef260d3974fa3f7be13c335f1
  oam_bug_ld_hli_a_round16 3bd0d3aa1ac59d3c3a367e6ea158a8dee84d913dd87554ac8702095d30855748
  oam_bug_ld_hli_a_round17 3020a5afd3b1eb7f6e418fdb6707c53fee7e7ee2ee9d2e59679fd64806855464
  oam_bug_ld_hli_a_round18 a1717e3f59a08befb0a73e949108917e542741a8213e0cfa0d0207c0be21cbc9
  oam_bug_ld_hli_a_round19 ace4e428d83a72ec0d61d3404bbb01e98c08050370356768d652c38027539237
  oam_bug_ld_hli_a_round20 ca6aa14f73bc93c9c2bf069e2d57aa75b53d89fec33600ae8e7d5687e6ced55a
  oam_bug_ld_hli_a_round21 72475ced66e6b3c2943a81dd10ff39a0c8351da54b7b6277b571730c4bc09b49
  oam_bug_ld_hli_a_round22 bba310456d77c4ee640286ba1ef45ab05f2fc24dba3cd3120dab9790a9736e39
  oam_bug_ld_hli_a_round23 2dd2ff233108d506d3a4b30bf4d9e72af39bebd1cbab7e45c3767bd165a2282c
  oam_bug_ld_hli_a_round23_fe40 9158d9f1bdd2a979d9bcb99c1f0f582ce92453dbba4a4662afde70213141c38a
  oam_bug_ld_hli_a_round23_fe41 b78d689add78672bf79ea473f7c66ff5856818a0806c260ba07f33d92dac2af7
  oam_bug_ld_hli_a_round23_fe42 abdd3ac9013421f1f394b482ac066dd912655a8e0933cabf2f902b49c2dcd9f3
  oam_bug_ld_hli_a_round23_fe43 57ca9b4cc3e297e3a877f2dded7b0bf605ca1f60eeed4d42b9fe89c65647c77e
  oam_bug_ld_hli_a_round23_fe44 7aeffbda521b841c3f939411dd97d9db326dccdf886921531fe28fa34cd3b27b
  oam_bug_ld_hli_a_round23_fe45 985f11e672f896bcbc13b7cd9050fd1bc591378931531e6cac3eb4e35111533c
  oam_bug_ld_hli_a_round23_fe46 b90f601d67ad42de68332fe150b5f9cb1684d0af8872669cc9a847c61f0de1f3
  oam_bug_ld_hli_a_round23_fe47 5e2a1c401e45a7f09eeda3410d81e28146c1afd296048e8ecbc26ae2a991e6ed
  oam_bug_ld_hli_a_round23_fe48 9389601720942e798b8aa4879c4a68d0825159a0f935d6efed8b328652a92ce2
  oam_bug_ld_hli_a_round24 0e31171773aa77ac27dca4f81cc2ffb73550051b6ce72d338de3dfc3e1ee12af
  oam_bug_ld_hl_a_round0 0ab6f0fc3bdfa235e861e39a2408a2bfa4211503f8c14da3f67e0391f75652a3
  oam_bug_ld_hl_a_round1 a120aa4a173dd817ab360e5f116796c7b5db86b6bcd43f239ba364cfa9b20f03
  oam_bug_ld_hl_a_round2 ff23811f11d115e7bc8c548e0890aa4093f4159e161d241f45a36547d1ad0a9c
  oam_bug_ld_hl_a_round3 11934eea5d32ad48d8d828f0d992ba41b5aa366c6be9008b736e88ff1e71e899
  oam_bug_ld_hl_a_round3_fe5a 3b34a274b9d90530415d00578f4d060cdee20c27b8c5229fc35f70ae295fe7d3
  oam_bug_ld_hl_a_round3_fe5c 1b7cff9e19e20d08b55321999b93e7fcdad7671a456842baa02a89770995b512
  oam_bug_ld_hl_a_round3_fe5f 57027e4ebe2accfdc7e26643e2e04a5534fe03eace22b5cc828e718fce16b5ae
  oam_bug_ld_hl_a_round3_fe58 7a3bcea53a623a74c6cf3ca7c228479b58c663a3bae06f61dd83e7658e62a737
  oam_bug_ld_hl_a_round3_fe59 ddeaa48d33361549f92bc0eecb0414c3d1894c56fae5e55f259d3426fe212ed2
  oam_bug_ld_hl_a_round4 19e2aa7569c4ffcf2948ca6f580bd37124afd6df5f46c9987175312798800e8e
  oam_bug_ld_hl_a_round5 e7e14db38450624da016d5b852dcd7296d7294320f84796bb16306455ba4d207
  oam_bug_ld_hl_a_round6 b3a5f0b9053888e68759964aafbbd3177dddf164a73103aea2c149df7a5c4226
  oam_bug_ld_hl_a_round7 aa9eacccb2c2215c69df78877a2219c242b5532bede50d29e1b6fa7c033c25d2
  oam_bug_ld_hl_a_round8 12098e5c8b032c9038de41daeb8ee4473511ad5aaf3ee6353c41a3f3d16bc156
  oam_bug_ld_hl_a_round9 7863dc4a58d38f37219060477c04c47c90eaff6bac236f4f94d1bed3ebc3dd77
  oam_bug_ld_hl_a_round10 df694a16346b49741562f922d78e7422a5597e244d1b897552e0cf051225ea43
  oam_bug_ld_hl_a_round11 7d2af1a8d8f3659f367d00e01236a63fba54163a303b4887453e1f3850641b52
  oam_bug_ld_hl_a_round12 50811e14b4552d19cf8d43b0b39dddf953ad67747540205d640ab3b65ba06e6b
  oam_bug_ld_hl_a_round13 7613b28a59aa6ccea50ae34eb2a18f76898898801c286178470174c8d3d440b8
  oam_bug_ld_hl_a_round14 b0d00af0790c11d93fdea505fddaad5bacc384137f2b72e7809a9f1973abc0ef
  oam_bug_ld_hl_a_round15 425dd0866e462a3edc9496162e44609a74bc272510951003ec0776810797729d
  oam_bug_ld_hl_a_round16 b30ddb654f33265a70090664a190c7264777c939e18ab2a87720b9bbff50e1a7
  oam_bug_ld_hl_a_round17 48f65eaae54fd7608f7d00168c96d459665797090f197d01e6651dcd505b4c2d
  oam_bug_ld_hl_a_round18 86a4893bbf1cfa9cd4f3ddf40b66f54dd797c9d8ead6246358e0a2e1495828c5
  oam_bug_ld_hl_a_round19 03469d681edcc63baa9bf8898a3e4247371c5571eaa7539a698ab5c6e6bc173b
  oam_bug_ld_hl_a_round20 fb2079b3bb664ca5b41c2355f5cf5912c2d784c8f09dabf29e8519cc2587fcc4
  oam_bug_ld_hl_a_round21 f4561a30e7bfa19de531c95e60f1bdc9dcbcd3402fb90918762d6d2ad5cdd932
  oam_bug_ld_hl_a_round22 8ab91d0b9970705332e48207fc5ec3072b55c58319fb0429ba019baa0cb5b7b3
  oam_bug_ld_hl_a_round23 ce03b70ff95f638569c9ad06b4e6d8b9718d1333b9ec4df4f0e1a7de6b75a6b3
  oam_bug_ld_hl_a_round23_fe40 39970b412b432c0a1c6887ec0c13e8c7aec702fe90030d938400290579278dcb
  oam_bug_ld_hl_a_round23_fe41 8a7db1ea9b68ce8e4b2ee9614375e654f075b15acab3123a75535d86beebf10b
  oam_bug_ld_hl_a_round23_fe42 3e0e776e2498a1224bdc6f1db9bd5b83259b6e178df844dd90460787926f5a71
  oam_bug_ld_hl_a_round23_fe43 0e364c87d3870d9de2c1e4389cde5b3adfc6aa022deea9ed73b3940b29fe4855
  oam_bug_ld_hl_a_round23_fe44 23b0fbb8693deab62590946cb67a1ac79ee6d5eb3d269dbb6f61df0d52fde622
  oam_bug_ld_hl_a_round23_fe45 121579d6d28ac2861985a7ecaf9bd1c3afe79e9a5250f304670e95e0d72a3814
  oam_bug_ld_hl_a_round23_fe46 e6ebd23190341fc54442a81516c6bcb706696a4625ba29315d06eab7fe333d15
  oam_bug_ld_hl_a_round23_fe47 565e469a63fbd5187212ff21ab94908e0bf1748d4c08f28728e19650dbba1705
  oam_bug_ld_hl_a_round23_fe48 80df8e61c19aab2ca89a96dac3f9723e07f4d9db6651bceebd6f82030025ba06
  oam_bug_ld_hl_a_round24 ad578aad0e550b72ac81b4f12e42b0c67c7668f8f93fe36b22665262c079bae9
  oam_bug_pop_round0 8f5e84e2219b0d1483b56ffcaf6685222f7fee0986e8244a3a07631ab20936c9
  oam_bug_pop_round1 df7165df357c50c2e7d4977e428ae2d747b2dd7b4d3698e72e647ae6ab99c371
  oam_bug_pop_round2 1129abb2c2789623719b02e72349770c9049eaf563c46912778f2592c70ed58e
  oam_bug_pop_round3 7a7357be9768c2ebfa650d6661712f52f0794af2e75a1babb82cf053b31b1b79
  oam_bug_pop_round4 89dc4cd2e09ed5c14fcdb90b089cb802107cadabad569ebb5331f7d605a6a2ac
  oam_bug_pop_round5 3727a2fddb15a91812242f22d44f030b08a7c78c654278ecd840b960fbb52065
  oam_bug_pop_round6 60b6b522e08913e541d89e6aa27073e7e73616cbf00c9d888f205af66883ebd6
  oam_bug_pop_round7 378d8070fceed3f7d11a24361f9fb487b61784b5a23326004328672d2178827f
  oam_bug_pop_round8 4a23c5bdc098f9e5c7fedd4abec74d41d7f0564fd26afac0902546aa3a9a0173
  oam_bug_pop_round9 64c813d7c6619e6cffa6bdc289a1e8f8f7288d4615aabd0a380f39cbba9a9a9c
  oam_bug_pop_round10 6a51130189601097c96bcbf057492ad7f321cbb8408a4647a6b7830471ac03bd
  oam_bug_pop_round11 1fa1ab4f2b296c114742a16691e6b4b9a3c6914a457a6fe11608b163620db6b3
  oam_bug_pop_round12 d3163b3ddff5e603ad9d475cefdd754d16e8bf8accaec7d06a457237965bb4b3
  oam_bug_pop_round13 81abbcc5464b4fcf42fca051d76d5e05289c8da45eb753e148db44dc89c63c67
  oam_bug_pop_round14 c75794dddb9e5285ab956c5bf4b2834349a32d0fe923ec7ad29c260e0fedc648
  oam_bug_pop_round15 65fd9bd75b3440bfee597aad421a0a0bbdb1f74173c4bc5c703dfa4e1777a5c5
  oam_bug_pop_round16 197fc025bb319ae879d18a819481021025268604b15102bd143f82c9cf1cb40d
  oam_bug_pop_round17 ba9e7654862c6c5965a6690fa1956ae7aeb45162b3ca7fa48270424de872ca32
  oam_bug_pop_round18 a596e2acd70187ca9c84fa60b949682914b95ef1ba878f8e460d5d605ed0c7cd
  oam_bug_pop_round19 4fcd3d4cc4bb4a5b6e0ecd3898992768bed4c45f8f2aa780a3006628b5914fc9
  oam_bug_pop_round20 cabf803704d566429de3431eca671d57fe01f80177b6010e018d2b8db98a049c
  oam_bug_pop_round21 48333e0df167152a7dc91312a080248f9aa5c068385c4af2f3f96938548e3a70
  oam_bug_pop_round22 f16521c2ccf68a3a2fbdbb68141de4c9e17dd8619a79c8639e4cf8dfa3a7f117
  oam_bug_pop_round22_fe4a fceb926c9abd338dbab88183c3863ca9312883013fd1d2b9b5bb7699510b0eb7
  oam_bug_pop_round22_fe4b 644cc9c3e9f85888ec0bf69b5ad9321f40b92f612ae2c0e5ece7310a49613e53
  oam_bug_pop_round22_fe4c f02b0706530a11a63bf60657ca10e62fe964612292eb42efdf723e6a580978d2
  oam_bug_pop_round22_fe4d dfd7f01a9b59dc040b7b21eaaf97a3ef9e4af0c0b09804ae64e2d532198d9d2d
  oam_bug_pop_round22_fe4e 416187ae2b3c1cc587f4b1fac341c7c1faf4fcc5f8b2899d83b86b71bed03cf9
  oam_bug_pop_round22_fe4f bccf36b53660bc8e73afd6421d5e08ead39e078df55fbb42b75f7a2df97f98d3
  oam_bug_pop_round22_fe40 942b61d603908787f60bc693b942383f31fbf3b39504f135cbe439c5d8c892c3
  oam_bug_pop_round22_fe41 71e11c3aa76949d4dad968928be55b6741a049d3fe63671df7a7a8b200c19d70
  oam_bug_pop_round22_fe42 939cefc3878d53cbad2c73be208de142b477cc05aa54704e5f09eb1a0499ac8d
  oam_bug_pop_round22_fe43 c67cbd2e3eea75ceb84bb62eb4cc6ac5e8f27151c22fab8bd6401f3c7383c10b
  oam_bug_pop_round22_fe44 039911e32f2b6984c6e70e003c25a4dfcd9701a283134bd7b239e2eb7ecd9cc8
  oam_bug_pop_round22_fe45 834f0760a492dc828fd0b598de360bae9cf524c79364c7ead3812ad85048a306
  oam_bug_pop_round22_fe46 6baec70452d74a210f9e83b1c36b81cca9c7664174d0bf47f94df8e8ff198915
  oam_bug_pop_round22_fe47 78b453d5780be3565ab08e1c86a7e2e1592d44194f714683f94db99c16a3a56e
  oam_bug_pop_round22_fe48 739a324f9838493c19722eced31f9d090143b662b201b433e75344acd5032c72
  oam_bug_pop_round22_fe49 88ffec6e6f49d6ee586b51376dfb0eac4a82e26444aa2d3fdf9963478c4e3c8b
  oam_bug_pop_round23 56564f4a6aa1ff089b687a26e0162cac1f6482c23a27111db8e672bea44d3e76
  oam_bug_pop_round23_fe4a c33d44a6476c68bad274550430820f95cdadcb09b843ae048ebbd681c9377fdf
  oam_bug_pop_round23_fe4b fcf8e00cd903e744c702c6860324690a3736f0525c7147cab021d64380c47cc3
  oam_bug_pop_round23_fe4c 4e0914c5a7720750762c6e4c3f4632ede25ee54a8a10707f305c935ca14fff3c
  oam_bug_pop_round23_fe4d 0845e122b2adf7e7cf806e78206cb338d1943b3a80084a83f728a34d698a707d
  oam_bug_pop_round23_fe4e 540ca6ddffbf7aa6a9f211034e18ebcad6b5ce170c745e0438040fc952b3ca9b
  oam_bug_pop_round23_fe4f 94decbe327e85d57fdfe61e8a5c3f6719e328be9ef4efe96f6c07b0b4c2d7006
  oam_bug_pop_round23_fe40 70b90697821e9c068f3690728d16a23f0bf0163efc73a8a7157f8da9b85e70a5
  oam_bug_pop_round23_fe41 b432b20ee9eed38ff9cc90fdaafcc78aa4bc5a016d57a21cdb9ef898e6898245
  oam_bug_pop_round23_fe42 25e21038d1d5858b8dd310bd7555450bf3a995a47f8a934f32a856d05a552bfc
  oam_bug_pop_round23_fe43 f66514e10cc29d4845d6728025e68c0c4759e63a07c672d0b8356335ebd99dca
  oam_bug_pop_round23_fe44 28285b2e58b1148a19f687d3f932969e6157c764042449d3725e02f8f133670e
  oam_bug_pop_round23_fe45 7f221f6a7bcf6218e340074b4161c70bcf7561e5e04664947e6be1c958b4e7ef
  oam_bug_pop_round23_fe46 8563e7a775d18eb3e2b5457ee88fd87decf9b3dc4f591ebf49794895765acc16
  oam_bug_pop_round23_fe47 5053e10f9f3970b67421e7d67de1e937dab3ad53754dd3ea2ee4b8f608b93642
  oam_bug_pop_round23_fe48 2a336724e4950f6dfbca0d676f4633a56bea79990d293b46730d9af4b479ca6d
  oam_bug_pop_round23_fe49 bac2c511cad79f5801318849bc461992e99c97e86f8fe79404e1d80a14f5d67a
  oam_bug_pop_round24 3e0beca7374961acab84ebd3d4402ea023368de8d055f50dff9da49e1cbb7393
  oam_bug_push_round0 bed595e7e46c76d0db9f1e7f1ccf13bab8da3817d4a98eeaadbb53957e0914f4
  oam_bug_push_round1 8fb2494a004a835ff48bf459db10dd9ff54c98e4b26b712be81d597192c5236c
  oam_bug_push_round2 d1f9b2103a1322cef25080060eb99fd645317734afb8fef6d3a04281b7028c65
  oam_bug_push_round3 8e5d2b4d8736f537216ebae8ca29441f05bf2048d947b833b90ecf1b58606e2a
  oam_bug_push_round4 9a0c0fd66ae84c9628bab47c2299f6c82301ba44710b1a5a5d4822b50aa04dc9
  oam_bug_push_round5 a32aadef22fe67dcfdde6d8ccfd29534042d801831cda5f2ef5f6f951e28bc2c
  oam_bug_push_round6 0d345833aa4729980b0c58a2a9ce71c3ce456ae426927086f84f3bdc3e56926e
  oam_bug_push_round7 19669fc497c964f090d229ccb7ecef8cb156fb5c386fbb86bbf7bea08014438b
  oam_bug_push_round8 96b907116475f93d68740c3e33283b5272698b7b2d2859ff10a7328e1691cd03
  oam_bug_push_round9 7b00ce4cada459a29b5f3020809cbdc08fe6af8b2fc17a04b37df0f19e214801
  oam_bug_push_round10 64bb8b739de08c846efb10333440a54c2cbf81a97a5a2f99fdbab5783c98d27f
  oam_bug_push_round11 8a1990172b5bd343565de74756c500bd484c1c9303b1da653af8628bb54049eb
  oam_bug_push_round12 070b33b0451e372671521d82af65a95318871a5431ecae71dc18511499f8f644
  oam_bug_push_round13 0963e129e022e43832d2b5846a7d936e0bcddf917aafe8a69aed22d52702ff33
  oam_bug_push_round14 bb12e56da567025c7572bfcaa59d80355bdb47c023c594a0423724a3032d89dd
  oam_bug_push_round15 7f93217d28f498b9c2dc23aa9da5586a93fe04661953a1698b2ba7f5ff7917f2
  oam_bug_push_round16 7549742c3728a621d6fcb3f245d9f3db906b3ae11146c561278a3927fdf42b75
  oam_bug_push_round17 ddb17622b94e3fe33740845186552f4e671a00728adfd0ffd4355b0733811253
  oam_bug_push_round18 b0441ab4a843f396950d16fa0c59e95ae3489016569943a2c0d79f50e7f3f6da
  oam_bug_push_round19 e161f394a715a5f2a495c83ec6368a982e1c95198063dfca21606aa3ed356942
  oam_bug_push_round20 39d9c895392c7503efd48ebb713bd7d9665bc31278da10ae7e0d72620ee55bc9
  oam_bug_push_round21 e4f3dd9064dfa66d1f07348ab959352984cc3fc78ffd1059cc70ef9bb7391cae
  oam_bug_push_round22 c6f52c3065f9303032806db836659ad4deac3548762141e40f8b783242427ad7
  oam_bug_push_round23 b2996587329c8edaecc36a5dadc6f03d7b76e1e8d54cf497000e6a4dacbb1bcf
  oam_bug_push_round24 ed366fdfb5c82f852fd422770bd53d347dcccd498742b096e61850728b5016a8
)

set(gb_docboy_files)
set(gb_docboy_names)
list(LENGTH gb_docboy_oam_bug_roms gb_docboy_len)
math(EXPR gb_docboy_last "${gb_docboy_len} - 1")
foreach(i RANGE 0 ${gb_docboy_last} 2)
  math(EXPR j "${i} + 1")
  list(GET gb_docboy_oam_bug_roms ${i} rom)
  list(GET gb_docboy_oam_bug_roms ${j} sha)
  list(APPEND gb_docboy_files "oam_bug/${rom}.gb" ${sha})
  list(APPEND gb_docboy_names ${rom})
endforeach()

# The phase 6 ROMs (docs/research/phase-6.md, "ROM test lists"), at the
# same commit, <path> <SHA-256> pairs: the gate's joypad, STOP and timer
# tests and the held-out's.
list(APPEND gb_docboy_files
  boot/boot_regs_joypad.gb
    5aac05fa9c34858fd512d3c4691490681e217e68ee3bcd95922c9a8997a9a9f2
  joypad/interactive/joypad_buttons_buttons_interrupt.gb
    91b548aaab1ae30f3ece63ea4668226606e3d2070e3b78a0e4f573a3839659b3
  joypad/interactive/joypad_buttons_dpad_interrupt.gb
    b5a620d582f30416645ffc03fe5d3a2305117538935fbdf91b8778bc292ba9d9
  joypad/interactive/joypad_buttons_interrupt_release.gb
    1bb4c6ca1c1b1698a19a9ed5e4a0d1c36659e50edbd9badfd0aedfd7bbd23b29
  joypad/interactive/joypad_dpad_buttons_interrupt.gb
    d0169fffb110cc1696bceb40b85a61fa663c6bd0f5489d106299b7db4e5cdffa
  joypad/interactive/joypad_dpad_dpad_interrupt.gb
    e4733a58b889e67aa74eb518e08639451dc94385779ce35461cd24fde6effa77
  joypad/interactive/joypad_dpad_interrupt_release.gb
    a518509a15743b72336f7253dab84a65219d7176018db729df4d759298a4f369
  joypad/interactive/joypad_keep_pressed_interrupt.gb
    93732e6e68416c05c9c977bd78f4fecc10bafff42eb3a268c9594f63db1635c5
  joypad/interactive/joypad_press_while_disabled_read_while_enabled.gb
    a81c3c08ca5f57aab5fe4a7520efc8f1f28d18318c10e07650206f023e6c031c
  joypad/interactive_visual/joypad_buttons.gb
    4d1b7262f9fc4071d3e8ddfd1ce38b5fdea35e054b41290f40fe726208bd0498
  joypad/interactive_visual/joypad_buttons_dpad.gb
    1852ddef70a5d6c20289fb6a23e2cc6a57b16244f401fefdc000628905ae3f38
  joypad/interactive_visual/joypad_dpad.gb
    5831e0194d929c927cd7b42ae9aa99469596474472f1fa97d6b123a6194a5253
  joypad/interactive_visual/joypad_none.gb
    998af605b2db829ddf0b24f9e5c56dd808befe6e0338ffa833cb635ba72a89f1
  cpu/interactive/stop_joypad0_interrupt0.gb
    630598b8dd91df0158e20e28e8123263070c934f32e4cbeb028946351eb4aac3
  cpu/interactive/stop_joypad0_interrupt1.gb
    f6fb0d57e06e8156c678d723a4f821f64cc02d914b1d73e4eadd588454a8f9f1
  cpu/interactive/stop_joypad1_interrupt0.gb
    9520189431859d6638f5a1825bf649ac17e8fefaf4df6cb71b9b006593b029b3
  cpu/interactive/stop_joypad1_interrupt1.gb
    796cdf70e00f03929c2629ec5789d80d1b16ae07dc87fc2dfde6de23d0f1d9ff
  cpu/interactive_visual/stop_immediate_exit.gb
    b3583457d1a6b84e34ff654e2d264004ba76b3723d381687531ccb2d093dabbb
  cpu/interactive_visual/stop_immediate_exit_joypad_interrupt.gb
    5f458b3f8465f0939e4e491c2235638c3f1ed19fc8560aab5b11668e77ae24bb
  timers/interactive/stop_read_tima_round1.gb
    721dd1cbb2257cb97ab061174cce3c5da09a5a4d477a1503061c8a0ca16b2a9f
  timers/interactive/stop_read_tima_round2.gb
    fa37286bf52f26c7bce00124c5d47dc14105ce968b8b032e21b71a1a442dabf2
  timers/interactive/stop_tima_falling_edge.gb
    85e7c52f89c83e66d387db44fd6c48028acc9d822a7aec8151ddde0860984d44
  interrupts/joypad_interrupt_timing_manual_ei_round1.gb
    d0a1299986c3f251e64472f3b692c2c75e12f5414e276854170a88ebea5aa706
  interrupts/joypad_interrupt_timing_manual_ei_round2.gb
    35d168c0e6e714588d0ea8bd51f9b34874e0254456280a7046b5f7a3338767b0
  interrupts/joypad_interrupt_timing_manual_round1.gb
    1b3170fbab4166ec1d31b3f7c199edf02ca7cb2a089ac282063944a5b0ecffb7
  interrupts/joypad_interrupt_timing_manual_round2.gb
    64998fe3783befc14d14e35144a748a26f546b01778c66ea2f9ece0f1616133f
  dma/interactive/dma_stop_during_transfer_timing_round1.gb
    87166e40ce4f3dbdd21b1594254c4b4cb6a42b794bd5ed73739df671a1ceb01d
  dma/interactive/dma_stop_during_transfer_timing_round2.gb
    a96c0d46c2617d3a579cf1d52dea6b17a8599d9073353370713e8d9e5f404205)

gb_rom_source(docboy
  URL https://raw.githubusercontent.com/Docheinstein/docboy/63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b/tests/roms/dmg/docboy
  FILES ${gb_docboy_files})

# The reference pictures of docboy's visual phase 6 tests, from its results
# folder at the same commit (tests/config/dmg.json names them).
gb_rom_source(docboy-results
  URL https://raw.githubusercontent.com/Docheinstein/docboy/63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b/tests/results/dmg/docboy
  FILES
    cpu/stop_immediate_exit.png
      3dfdc40eb86c5d953e379ac55bca5c4695aaa14aed0ae8c6e1aff48424efa15e
    joypad/joypad_buttons_a.png
      ddca607c05a788cb852502f7b41849a909a7aae4a05232254908fcb4d8957428
    joypad/joypad_buttons_b.png
      d0c391d4782fd36d0b52754d4c17108c8768db65b6e4b7bd0674b5b1a2ed3b72
    joypad/joypad_buttons_dpad_a.png
      b0cda120a731136ff7d7390ba23a369e8302bfe6f827353b9f5853d74b9dffb3
    joypad/joypad_buttons_dpad_a_right.png
      b0cda120a731136ff7d7390ba23a369e8302bfe6f827353b9f5853d74b9dffb3
    joypad/joypad_buttons_dpad_idle.png
      ce5f2e76c53ad2dc4d5dde6f313d6780d1683055a7aff916133fc611c7363745
    joypad/joypad_buttons_dpad_right.png
      b0cda120a731136ff7d7390ba23a369e8302bfe6f827353b9f5853d74b9dffb3
    joypad/joypad_buttons_idle.png
      9fa2d24f757735e4862cc251d2559624c8fb5bc1cdf0f4e66a0834d841cc5d54
    joypad/joypad_buttons_select.png
      7ca95b31e80732439f9a6afd63160a90304469d77702e220a2a9d318041b1b26
    joypad/joypad_buttons_start.png
      211d2bb9d0ee291789fc2a0990eb02831f6f76e21338d75766ffced9abf1d26b
    joypad/joypad_dpad_down.png
      beb37a5fb0f835ed01868a053e88511ca998580bb2c2ed81628037b7e45c72bf
    joypad/joypad_dpad_idle.png
      b63f231f5b633f95cfee1434cb0271cdf8a88a729dec0130661c863d78f02fb8
    joypad/joypad_dpad_left.png
      97d8a8b57c1fe3cc24f81e34d9ef211cecad547a5f3004c3b6e1b4dafe38be33
    joypad/joypad_dpad_right.png
      01ca9cfaec6828f8f3c4a7055ba6ad1106ab95ef1d389bd8382c1b99affbd826
    joypad/joypad_dpad_up.png
      6f390b301e8abf0ce051449fa64ffbe3a689f44112f82b8ee76cd00a092ac3b4
    joypad/joypad_none_a.png
      0bdf80c7114b846719ae0e4484db94c4daae1e778e5c3ce391fd26602673cd6d
    joypad/joypad_none_a_right.png
      0bdf80c7114b846719ae0e4484db94c4daae1e778e5c3ce391fd26602673cd6d
    joypad/joypad_none_idle.png
      0bdf80c7114b846719ae0e4484db94c4daae1e778e5c3ce391fd26602673cd6d
    joypad/joypad_none_right.png
      0bdf80c7114b846719ae0e4484db94c4daae1e778e5c3ce391fd26602673cd6d)

# Known failures of the phase 5 held-out run (docs/research/phase-5.md,
# "Held-out run"), registered EXPECT fail: green while their verdict is
# fail, red the day they stop failing. SameBoy (GB_MODEL_DMG_B) fails the
# same twenty, and tools/sameboy-compare finds no divergence on any of them
# until the failure path reads JOYP (phase 6). They take SameBoy's DMG-B
# formulas that its author calls revision- or instance-specific, where
# docboy's DMG differs: the reads at rows $40 and $80, and the writes at
# the mode 2 edges (rows $00 and $A0) at these addresses.
set(gb_docboy_known_fail
  ld-a-hl-round11 ld-a-hl-round19 ld-a-hli-round11 ld-a-hli-round19
  pop-round10 pop-round11 pop-round19
  ld-hl-a-round3-fe5c ld-hl-a-round3-fe5f
  ld-hl-a-round23-fe40 ld-hl-a-round23-fe46 ld-hl-a-round23-fe47
  ld-hl-a-round23-fe48
  ld-hli-a-round3-fe5c ld-hli-a-round3-fe5f
  ld-hli-a-round23-fe40 ld-hli-a-round23-fe46 ld-hli-a-round23-fe47
  ld-hli-a-round23-fe48
  push-round22)

foreach(rom IN LISTS gb_docboy_names)
  string(REPLACE "_" "-" name "${rom}")
  string(REGEX REPLACE "^oam-bug-" "" name "${name}")
  set(expect "")
  if(name IN_LIST gb_docboy_known_fail)
    set(expect EXPECT fail)
  endif()
  gb_rom_test(docboy-oam-bug-${name} PHASE 5
    SOURCE docboy
    ROM "oam_bug/${rom}.gb"
    DETECTOR memory-byte STOP memory-result
    MEMORY ADDRESS 0xFFF0 PASS 0x01 FAIL 0x02
    BUDGET_FRAMES 1424
    ${expect}
    LABELS held-out)
endforeach()

# --- Phase 6: joypad and STOP ---

# docs/research/phase-6.md, "ROM test lists" and D7. Each test takes
# docboy's input script from tests/config/dmg.json, with times counted in
# clocks from $0100: docboy's runner starts there with no boot ROM, as
# these tests do here. The result byte and the budget are the oam_bug
# suite's above, as dmg.json gives every one of them.
#
# PHASE 6: the tests STOP makes pass are pending (pending.cmake); the
# joypad's pass since it landed (D6, second step). The others passed from
# the start and stay gate tests, so the joypad cannot break them: an
# unselected row raises no interrupt (joypad_buttons_dpad_interrupt,
# joypad_dpad_buttons_interrupt), nothing is shown with neither row
# selected (joypad_none) and stop_immediate_exit ends on a blank screen.
set(gb_docboy_result
  DETECTOR memory-byte STOP memory-result
  MEMORY ADDRESS 0xFFF0 PASS 0x01 FAIL 0x02
  BUDGET_FRAMES 1424)

# The visual tests are judged at the end of the same budget on the last
# complete frame (docs/research/phase-4.md, D3): docboy checks its picture
# about every 1.4 frames until it matches, which gb-romtest never does
# (phase-1.md, D2). docboy draws them with its default DMG palette,
# DEFAULT_APPEARANCE (src/docboy/docboy/lcd/colormap.h, RGB565 $84A0,
# $4B40, $2AA0, $1200), saved as RGB888 by scaling each channel to 255
# and rounding down (tests/testutils/testutils/framebuffers.cpp).
set(gb_docboy_palette 839500 4A6900 295500 104000)
set(gb_docboy_picture
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1424)

# Gate criterion 1: JOYP after the boot ROM.
gb_rom_test(docboy-boot-regs-joypad PHASE 6
  SOURCE docboy ROM "boot/boot_regs_joypad.gb"
  ${gb_docboy_result} LABELS gate)

# Gate criterion 2: the interrupt, pressed right after the test's LD B,B
# (D12). <ROM> <button> pairs, from dmg.json.
set(gb_docboy_joypad_interrupt
  buttons_buttons_interrupt a
  buttons_dpad_interrupt up
  dpad_buttons_interrupt a
  dpad_dpad_interrupt up
  keep_pressed_interrupt a
  press_while_disabled_read_while_enabled a)
list(LENGTH gb_docboy_joypad_interrupt gb_docboy_len)
math(EXPR gb_docboy_last "${gb_docboy_len} - 1")
foreach(i RANGE 0 ${gb_docboy_last} 2)
  math(EXPR j "${i} + 1")
  list(GET gb_docboy_joypad_interrupt ${i} rom)
  list(GET gb_docboy_joypad_interrupt ${j} button)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(docboy-joypad-${name} PHASE 6
    SOURCE docboy ROM "joypad/interactive/joypad_${rom}.gb"
    ${gb_docboy_result}
    INPUTS ld-b-b:${button}:press
    LABELS gate)
endforeach()

# Released after the test's LD C,C, they wait for an interrupt on the
# release, which only switch bounce raises (SameBoy with its bouncing on;
# docboy raises it on the release itself). Bounce stays out of the core
# (docs/ROADMAP.md, phase 6; phase-6.md, D3): EXPECT fail, which SameBoy
# without bouncing reports too ("What SameBoy does on the gate tests").
foreach(button_rom a/buttons up/dpad)
  string(REPLACE "/" ";" button_rom "${button_rom}")
  list(GET button_rom 0 button)
  list(GET button_rom 1 rom)
  gb_rom_test(docboy-joypad-${rom}-interrupt-release PHASE 6
    SOURCE docboy ROM "joypad/interactive/joypad_${rom}_interrupt_release.gb"
    ${gb_docboy_result}
    INPUTS ld-b-b:${button}:press ld-c-c:${button}:release
    EXPECT fail)
endforeach()

# Gate criterion 2, visual: each of dmg.json's 26 input cases is one test,
# "<ROM>/<picture>/<inputs, joined by commas, or ->". A press at 0 and its
# release at 4 shows the idle picture again.
set(gb_docboy_joypad_visual
  "buttons/idle/-"
  "buttons/a/0:a:press"
  "buttons/b/0:b:press"
  "buttons/select/0:select:press"
  "buttons/start/0:start:press"
  "buttons/idle/0:a:press,4:a:release"
  "buttons/idle/0:b:press,4:b:release"
  "buttons/idle/0:select:press,4:select:release"
  "buttons/idle/0:start:press,4:start:release"
  "buttons_dpad/idle/-"
  "buttons_dpad/a/0:a:press"
  "buttons_dpad/right/0:right:press"
  "buttons_dpad/a_right/0:a:press,0:right:press"
  "dpad/idle/-"
  "dpad/right/0:right:press"
  "dpad/left/0:left:press"
  "dpad/up/0:up:press"
  "dpad/down/0:down:press"
  "dpad/idle/0:right:press,4:right:release"
  "dpad/idle/0:left:press,4:left:release"
  "dpad/idle/0:up:press,4:up:release"
  "dpad/idle/0:down:press,4:down:release"
  "none/idle/-"
  "none/a/0:a:press"
  "none/right/0:right:press"
  "none/a_right/0:a:press,4:right:press")
foreach(case IN LISTS gb_docboy_joypad_visual)
  string(REPLACE "/" ";" case "${case}")
  list(GET case 0 rom)
  list(GET case 1 picture)
  list(GET case 2 inputs)
  set(name "${rom}-${picture}")
  if(inputs STREQUAL "-")
    set(inputs "")
  else()
    string(REPLACE "," ";" inputs "${inputs}")
    if(picture STREQUAL "idle")
      # The press-and-release cases: named after the button released.
      list(GET inputs 0 first)
      string(REGEX REPLACE "^[0-9]+:([a-z]+):press$" "\\1" button "${first}")
      set(name "${rom}-${button}-released")
    endif()
  endif()
  string(REPLACE "_" "-" name "${name}")
  gb_rom_test(docboy-joypad-visual-${name} PHASE 6
    SOURCE docboy ROM "joypad/interactive_visual/joypad_${rom}.gb"
    ${gb_docboy_picture}
    REFERENCE "joypad/joypad_${rom}_${picture}.png"
    REFERENCE_SOURCE docboy-results PALETTE ${gb_docboy_palette}
    INPUTS ${inputs}
    LABELS gate)
endforeach()

# Gate criterion 3: STOP's branches, with docboy's clock inputs.
foreach(rom_input
    stop_joypad0_interrupt0/8192 stop_joypad0_interrupt1/8192
    stop_joypad1_interrupt0/0 stop_joypad1_interrupt1/0)
  string(REPLACE "/" ";" rom_input "${rom_input}")
  list(GET rom_input 0 rom)
  list(GET rom_input 1 at)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(docboy-${name} PHASE 6
    SOURCE docboy ROM "cpu/interactive/${rom}.gb"
    ${gb_docboy_result}
    INPUTS ${at}:up:press
    LABELS gate)
endforeach()

gb_rom_test(docboy-stop-immediate-exit PHASE 6
  SOURCE docboy ROM "cpu/interactive_visual/stop_immediate_exit.gb"
  ${gb_docboy_picture}
  REFERENCE "cpu/stop_immediate_exit.png"
  REFERENCE_SOURCE docboy-results PALETTE ${gb_docboy_palette}
  INPUTS 0:a:press 131072:a:release 262144:a:press
  LABELS gate)

# It needs a joypad interrupt while A stays held, which only switch bounce
# gives: out of gate criterion 3, registered EXPECT timeout so a change of
# behaviour shows (maintainer's decision, phase-6.md, D10).
gb_rom_test(docboy-stop-immediate-exit-joypad-interrupt PHASE 6
  SOURCE docboy
  ROM "cpu/interactive_visual/stop_immediate_exit_joypad_interrupt.gb"
  ${gb_docboy_result}
  INPUTS 0:a:press 131072:a:release
  EXPECT timeout)

# Gate criterion 4: DIV and the timer in STOP.
foreach(rom stop_read_tima_round1 stop_read_tima_round2
            stop_tima_falling_edge)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(docboy-${name} PHASE 6
    SOURCE docboy ROM "timers/interactive/${rom}.gb"
    ${gb_docboy_result}
    INPUTS 65536:a:press
    LABELS gate)
endforeach()

# Held-out (docs/ROADMAP.md, phase 6): disabled until phase 6 closes
# (GB_RUN_HELD_OUT=ON). dmg.json gives the joypad_interrupt_timing_manual
# tests no input.
foreach(rom joypad_interrupt_timing_manual_round1
            joypad_interrupt_timing_manual_round2
            joypad_interrupt_timing_manual_ei_round1
            joypad_interrupt_timing_manual_ei_round2)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(docboy-${name} PHASE 6
    SOURCE docboy ROM "interrupts/${rom}.gb"
    ${gb_docboy_result}
    LABELS held-out)
endforeach()
foreach(rom dma_stop_during_transfer_timing_round1
            dma_stop_during_transfer_timing_round2)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(docboy-${name} PHASE 6
    SOURCE docboy ROM "dma/interactive/${rom}.gb"
    ${gb_docboy_result}
    INPUTS 65536:a:press
    LABELS held-out)
endforeach()
