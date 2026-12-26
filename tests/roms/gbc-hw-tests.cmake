# AntonioND's gbc-hw-tests on the AGB (docs/research/phase-16.md, D6, D8,
# step 3; "Step 3 as built").
#
# Each ROM measures something, writes what it read to the cartridge's
# battery RAM and stops there; beside it are the RAMs its author read back
# after running it on real consoles, real_<console>.sav. The battery-ram
# detector compares gb-c's RAM with one of them, over the dump's length
# (tools/gb-romtest/detect.h). The repository has no release, so the files
# are fetched one by one at a pinned commit, a SHA-256 each (MIT licence).
#
# One row a ROM: the Game Boy Advance's dump (real_gba.sav) where there is
# one, and the Game Boy Advance SP's (real_gba_sp*.sav) otherwise, which
# the name says at its end. 28 of the 31 ROMs with both have the same bytes
# in them. The author records neither console's chip revision. The CGB's
# and the DMG's dumps are not used in this phase (D6).
#
# From the post-boot state. 400 frames: every ROM below but the held-out
# ones has its RAM as it will stay by frame 200, but for tac_set_everything
# and sc_change_freq_gbc, by 400; and the AGB's boot ROM, with 300 frames
# more, changes no result (measured, step 3). Thirteen need more, below.
#
# Held-out (docs/ROADMAP.md, phase 16 gate): the SP's dumps of interrupts/,
# lcd/mode2/, lcd/mode3/ and lcd/lcd_frame_timings/ly_equals_lyc/, 46 rows,
# disabled until the phase closes. The three ROMs of those directories with
# a GBA dump are gate tests. So are 14 rows since the held-out run of the
# closing (phase-16.md, "Step 10: the held-out run"): 13 had not ended by
# frame 400, and joy_interrupt_manual_delay waits for a button.
#
# Pending (pending.cmake): the LCD's turning off (step 8).
#
# Known failures, EXPECT fail: green while their verdict is fail, red the
# day they stop failing. The dma, speed_change and tac_set ones are held to
# their bytes here and the others to SameBoy's trace
# (tests/sameboy-compare/agb.cmake), so a different failure shows. The first three have a GBA's dump:
#   - dma_valid_sources_dmg_mode, _gbc_mode and hdma_valid_sources: the
#     cartridge's RAM answers an OAM DMA and an HDMA from $E000 up, which
#     GBCTR leaves to the cartridge and a board that decodes A14 does not
#     do. gb-c and SameBoy read $FF and the open bus there (phase-16.md,
#     "Step 6 as built"; maintainer's decision, 2026-12-24).
# The rest are SP dumps with no GBA dump beside them, which the
# maintainer's decision Q1 does not follow by itself:
#   - speed_change_timing_fine: 2 of 8 bytes, TIMA's one count more across
#     a speed switch's pause. gb-c and SameBoy read $F5 where the GBC and
#     the SP both read $F6, on the CGB-E too: no difference of the AGB.
#   - tac_set_timer_disabled and _2, tac_set_when_inc_16, _64, _256 and
#     _1024: the SP's TAC glitch, narrower than the GBA's, which gb-c has
#     and SameBoy does not (M8, "Step 7 as built"). 20 bytes of the first
#     and 12 of each tac_set_when_inc differ. _2 passes both with and
#     without it, so it is a gate test.
#   - mode1_disablestat_end: the end of mode 1's STAT source (M9); step 8
#     reads it again.
#   - sc_change_freq_gbc and sio_irq_delay: the serial port (M10, out).
#   - joy_interrupt_manual_delay: with a button held, writing P1 raises the
#     joypad interrupt, which every console dumped (GB, GBP, GBC and SP)
#     takes one or two instructions later than gb-c and SameBoy, so A is
#     $30 there and $00 here, on the DMG-B, the MGB and the CGBs too. It is
#     an open fault of the joypad interrupt, not of the AGB. SameBoy leaves
#     the DMG's circuit that filters the lines as a TODO
#     (Core/joypad.c:135).

# <directory>, <ROM> <SHA-256>, <dump> <SHA-256>.
set(gb_gbc_hw_rows
  cpu/corrupted_stop
    stop_corrupted.gbc
      6a235b8d138f253bcbd7fc61124f30d01fed23c07cdb3f91f79689d5629d55ba
    real_gba_sp.sav
      72ac836ef36db057d9acd26168a30139e60058e87f0828c3911abd528747deae
  cpu/cpu_registers_initial_dmg
    cpu_registers_initial_dmg.gbc
      6ccb2e23d8468b12dd67875cd70c595825fdef1bbb6e36c1c6cfe955e2795c82
    real_gba.sav
      4f185cf9d4497c2b9db2515343bbee3bbb06cc5ba8206b2988698fa7509df535
  cpu/cpu_registers_initial_gbc
    cpu_registers_initial_gbc.gbc
      6baff7b9a1204942208007b2140bb958a81341843eb82a115c6880b8e8b6dbe6
    real_gba.sav
      34eb74c6f1ec08ba369d31b2b86e6edb99a639bfd579c510fa0f7791605a411a
  cpu/halt_bug_test
    halt_bug_test.gbc
      9f9ebb7d035aab0b0663675a5a1b59fb80b4c5671f0cd474665215904dc48054
    real_gba_sp.sav
      69d5162802e2abd37999d588c2b0006330d90dbb4d9d536c8455ecd72b1763bf
  cpu/halt_bug_timing
    halt_bug_timing.gbc
      98af053ae35b62cabb77d0898e8f89b32b99a75520f9d9f5b03950e6fa360091
    real_gba_sp.sav
      4a2e66d97c9b25aee590a3de9166e05d39e059f1478f787c7d0e606258e6144a
  cpu/halt_if
    halt_if.gbc
      02719b3d3d76875797beb0f8bb5b8ce5668a680f2ddd41e0a0b12f8748c2f59e
    real_gba.sav
      85716947760373bf22e3fd2e73ef12b8a23d5dfb0c72d2f2f696fd4e27e4de0e
  cpu/halt_strange_things
    halt_strange_things.gbc
      cb4b5c391fd0e16198264bf07fb748423fbb9f7b8a1a1093816a94ca9b32f700
    real_gba_sp.sav
      3c563a69ffb0b0de94b545c6815f1126fde9c8fc96e651214acc31861df56206
  cpu/speed_change_cancel
    speed_change_cancel.gbc
      2ea45156a7a27c3a5faf4cf265bfe81ff3a4bb75f88953145e887160056df813
    real_gba_sp_not_pressed.sav
      443ce576ff7ab0aa1524663f72b3580c85680736de584befe669e2269ef8c79e
  cpu/speed_change_cancel
    speed_change_cancel.gbc
      2ea45156a7a27c3a5faf4cf265bfe81ff3a4bb75f88953145e887160056df813
    real_gba_sp_pressed.sav
      d0301491d8346c6d2ef0baf37dbcfe3f85d10aa0d450cfbe75129d2fba8bff56
  cpu/speed_change_timing_coarse
    speed_change_timing_coarse.gbc
      9946e8bd86ae974041f0e66d1ee68977a972abafeaa6b9c2215578178d38c8f2
    real_gba_sp.sav
      79ba49cd0dca668d7b65949292ec7b7442b451af151fe0122acf834e18dd376b
  cpu/speed_change_timing_fine
    speed_change_timing_fine.gbc
      60c4818ef2bf59bbab43a4bc409c7bf666606e77ecf1a04ec8acac4b2270a467
    real_gba_sp.sav
      07f3c206b8ec118cde57fcb599f0acf422b0a5c4364fcf5dc1bb849f7c30c5fb
  dma/dma_copy_during_halt_speed
    dma_copy_during_halt_speed.gbc
      9916b078cc6a81f7869a017f81c56546942a063d7ae032d37ca33c86eb5f0159
    real_gba.sav
      4c591e06b505af117073aae7deb90cf19fd52c08bd733766b6234cf124b46209
  dma/dma_halt_stop_speedchange
    dma_halt_stop_speedchange.gbc
      3c5eeda61dc8c4690f2f4f8488655c6d3a0e189dd024d6e6559a36ed248a5612
    real_gba.sav
      21b7a1c147a9c92a06fa74f88d7c08e7377ccfea2411670971f3fe95aa71c865
  dma/dma_restart
    dma_restart.gbc
      0e9b1cc282c79866c33658a2d8ffa32323ecf4696eea343be1f58083643f1343
    real_gba.sav
      1ea7e6e2e9caefe173835bf402d93d6ffa9d02d224bcbffe9119134de2ceef77
  dma/dma_timing_1
    dma_timing.gbc
      ee7f6f5d973822ddf93703464524c8cd50b8342d9f0e909021f47803741cff6c
    real_gba.sav
      1ea7e6e2e9caefe173835bf402d93d6ffa9d02d224bcbffe9119134de2ceef77
  dma/dma_timing_2
    dma_timing.gbc
      5696c3c0543c944a959f560e457f796dc2bf22c825b19b613a1f527dba902664
    real_gba.sav
      98d6b6c1804c06067c3c5083a182872753a56d4b1979203fca32ead8e4ff78e4
  dma/dma_timing_dblspeed
    dma_timing_dblspeed.gbc
      a7bc42a93cc6bd1800f1a41ad9d0938b9cc8099a46aaaea8a52c099646a1068b
    real_gba.sav
      1ea7e6e2e9caefe173835bf402d93d6ffa9d02d224bcbffe9119134de2ceef77
  dma/dma_timing_lcd_on
    dma_timing_lcd_on.gbc
      ff0dce6c97b5de7b0bb022d78451febbbc3539430f826530221475e62f7cf94b
    real_gba.sav
      83abf8768beb57dfc64901cff78b19a2c1f637b42f92d70bf6a0e2da3fc9dd66
  dma/dma_valid_sources_dmg_mode
    dma_valid_sources_dmg.gbc
      4dd5404374b356c91edaa9184e8f96a45c7824484ef15cc6002235a113d4bd2a
    real_gba.sav
      2d4814e3de209acbab112cb73fa7a2e709af2c6a4ae2497d1c23f2fb8f8d4a8c
  dma/dma_valid_sources_gbc_mode
    dma_valid_sources_gbc.gbc
      d44877b3eff19595753c698fcab7d90fef2f7d217dd4a730b3bbd28a5c0a4fb6
    real_gba.sav
      31804c169c351d7b4d34e90bea3a7ed7a0439918d42103bf3c9cd06a2b45a926
  dma/gdma_irq
    gdma_irq.gbc
      467049d05ee5b35fd39eed1672012a955f55e9529d58fcdef5ee3ed9f50b410d
    real_gba_sp.sav
      6bd4d4a0839b497a91840141bff2289af28dfda8aa427f4cb3848bf37d6e69b4
  dma/gdma_timing_coarse
    gdma_timing_coarse.gbc
      27522add63a40d94c172b98afc72ae54d5feb4e8353a35eca4a8adfa753fdafb
    real_gba_sp.sav
      0c503a4c3049295d718a59946bfc671db97f5d9ebef22c03d48f87888e87d342
  dma/gdma_timing_fine
    gdma_timing_fine.gbc
      9ddc1c2c2db4f436b028f7d581095293e0af1fcd04b6de5b203306c09dfa4a69
    real_gba_sp.sav
      77bd29601bd2ea46bf0036bc460e01ec4932d59250573cb683412f0d5339e062
  dma/hdma_halt
    hdma_halt.gbc
      edfe10bf0d76d80072b9d527cd84006ffba2c570a70217207a3c3549c0db9a10
    real_gba_sp.sav
      43f3a3248527bf09363b62e5879c62cab0dfde4935e9c9a2b7940b3517ed0e7e
  dma/hdma_modify_address
    hdma_modify_address.gbc
      1dee6b6d846984e1467e63537a2044a169c30c8bb0f772585346e999bd12ab2a
    real_gba_sp.sav
      8d75dbea214262fab594ca871de7a1831d5d75544c15c82a6763563f70f9c14e
  dma/hdma_start
    hdma_start_test.gbc
      54168fabb8a602e616d20826df56bc37f53e15d1e08831e17731284db236c206
    real_gba_sp.sav
      24c83ea5a010fdc245f8a9323837a8b19ef07b3ac5ec9b0d3f6e21a0f5edb04e
  dma/hdma_start_2
    hdma_start_test2.gbc
      4fdf3c01cf1b5fb506181d340c3e26f41411da2e386120e77855559e0ce5d230
    real_gba_sp.sav
      7149ae61700acfa0f31fd2202addc650b178add87c21a18f2649c7b7ef782e0c
  dma/hdma_start_3
    hdma_start_test3.gbc
      6d3fb5290c9a0e0c46e1f8b3d5c5ed74c16a19faceaeae8e61a0b1e7a12e4027
    real_gba_sp.sav
      66114b09c085202592e1a60a4fe3529307d355fac188e503c77df0694ca0a15d
  dma/hdma_timing_fine
    hdma_timing_fine.gbc
      482fbe76cfc995bbeb55ab4077e60885fdb629a5e3d3a5ee541228e0a971ee98
    real_gba_sp.sav
      7d6afecb84c40dad4a14f6defc163ee26ab41e0bb62e0ebb59297eca9637c40f
  dma/hdma_valid_dest_swap_bank
    hdma_valid_dest_swap_bank.gbc
      6f94688332c64ccad6e5e9abc40b585cf8bf358e85d9afeb63fde97c42cae1ea
    real_gba.sav
      e77ab1aaf841162fc28c652eaa5045ac7d2a23e786dc8e7d823d7080362fee74
  dma/hdma_valid_sources
    hdma_valid_sources.gbc
      02210a8caa15490b619af1e99ed4af4f684ff5f722cd72ffc6e15d7c86e25332
    real_gba.sav
      ac6436105e8f9192aa813e0071f3661a85a81774230b6c1a8a3a931feb1c8a86
  interrupts/halt_exit_timings_ime_disabled_dmg_mode
    halt_exit_timings_ime_disabled.gbc
      21f2c417c92006b336e73a98126e9cb2c8278dc2a1bebd4aaf4b18e1ca01fb64
    real_gba_sp.sav
      275150a9323ee441ab09a31716b289894f8eabf05951451f745a1b4e3441422c
  interrupts/halt_exit_timings_ime_disabled_gbc_mode
    halt_exit_timings_ime_disabled.gbc
      d465bc55c0a4e956a05998f73f444ef8608a4a0a9a418725f4cc5bf0f2fff88f
    real_gba_sp.sav
      9cfd81cdcfa414472b01c516dc0f3b24f846f9854b387ca2c1cc396d8355709c
  interrupts/halt_exit_timings_ime_enabled_dmg_mode
    halt_exit_timings_ime_enabled.gbc
      b5e9a125c84ab29417d1ce0c94726b91e7003ef851b63b674ccabde4bd83b08a
    real_gba_sp.sav
      ec568e083b8a342f1cac4e01570ae4a039a428ae0e072a1d2e07277c3326323e
  interrupts/halt_exit_timings_ime_enabled_gbc_mode
    halt_exit_timings_ime_enabled.gbc
      ae10b9d4a5d06047777bdc40dc49e91af001ba172e1d037a00181fc811c9f8cd
    real_gba_sp.sav
      cea27288fe44b3825d7b56cfa6cdce91b99e771e7604ad1b160987981ebce7ac
  interrupts/int_timing_halt_dmg_mode
    int_timing.gbc
      b7b4fac501ffd50c557a5179909d64a47b0a9282b124c1c87cd71e6be8809fba
    real_gba_sp.sav
      0da43df76be1c380f1fbc850d2cf2ce9990d373f98e751a74fbdfffbcb0d579b
  interrupts/int_timing_halt_gbc_mode
    int_timing.gbc
      eb2196421036f8e1cc87d030785e786f55332408b37179f4c0fc17f929e5c680
    real_gba_sp.sav
      ca2effa0ecfc6e55849f4388f8760d4c74f2344dcc6285b049cf3eab8ef47b68
  interrupts/int_timing_no_halt_dmg_mode
    int_timing.gbc
      af8ba3f31f28d9a021e256e669f1a355ba8874e1ea088d263d9ac67abd7ffbc3
    real_gba_sp.sav
      b5772a64f6221a89ce4dbe09d2c435bb3b924a11f2246492b52a6fbf2b3a4589
  interrupts/int_timing_no_halt_gbc_mode
    int_timing.gbc
      91589ae48e0307f3c0272f9e0f2c45bac06c3fa258ff1060ee49ff56e381b5d5
    real_gba_sp.sav
      6d267a15e89c0342666bbf9eb3e785bceab7a6ce8fa44be8724138abbfd36b4b
  interrupts/joy_interrupt_manual_delay
    joy_interrupt_manual_delay.gbc
      a96195e9861a5328244ce56db55903c72c406450700425d813d24418e9169345
    real_gba_sp.sav
      f630a78b7507375cafa37d4c3a462787b045a2d61992bf10cbf2031c11bb4d04
  interrupts/lcd_irq_delay_timer_halt_dmg_mode
    lcd_irq_delay_timer_dmg_mode.gbc
      c0b5cefc3760139ace0d1d04c09651970da01d6be07d7a94dbe930b8bee77527
    real_gba_sp.sav
      a01036e540b320e02ba4ea9074641ea8de73a8e64eb44d02dc4c409d903a33f1
  interrupts/lcd_irq_delay_timer_halt_gbc_mode
    lcd_irq_delay_timer_gbc_mode.gbc
      738835023f5c17d84361dd34276a0570d58a0907b32c57cfd95af684c0bfcebb
    real_gba_sp.sav
      5dcdf54953da5779e193d64e7c7d46f2ce41aa56f8b574264f2c37dafc6bb980
  interrupts/lcd_irq_delay_timer_no_halt_dmg_mode
    lcd_irq_delay_timer_no_halt_dmg_mode.gbc
      d1c2cbdea25adf2cf31e5bb0d0be212b236c05f18f92910c68d2e33c22d6cd73
    real_gba_sp.sav
      b1409b500e81911c492551ab60e4e0c6dedea66af4382ebe19b42f5fd0f29ccf
  interrupts/lcd_irq_delay_timer_no_halt_gbc_mode
    lcd_irq_delay_timer_no_halt_gbc_mode.gbc
      259c177fa49a9314dd2968cbd87edcc032bd1907fb39fc563d3637102e8e0926
    real_gba_sp.sav
      1a1451b65e38b6e26c705c62da0424adae4fa642b2cdad22818d1fa58afb590e
  interrupts/serial_int_handle_timing_dmg_mode
    serial_int_handle_timing_dmg_mode.gbc
      31851417348887b4d6a2eec06e11dd64b5671b7c9ac5b41c0171bc7de32e8ba8
    real_gba_sp.sav
      1f4bb613eb63d6418d70126efc1b2728f3688b0cc5ea865d59d80334d9f8fff0
  interrupts/serial_int_handle_timing_gbc_mode
    serial_int_handle_timing_gbc_mode.gbc
      1077da492063466e69254805cf8517df4d5f6b2fb4e6ac84a542fb38971bd392
    real_gba_sp.sav
      4f2f4042e8d33f5fbc140d6c324af35ac6cdf2446523939c785525886ad93dbb
  interrupts/set_clear_ime_delays
    ei_ime_delay.gbc
      23939783e51b2d5b0f0e82e790a9937d436d88ff30b6b0135389fa9303e850a8
    real_gba_sp.sav
      9ea521b55b0df225303670b9251ab656d974f6a9d18e15c8a583c8d2db972c24
  interrupts/timer_int_handle_timing_dmg_mode
    timer_int_handle_timing_dmg_mode.gbc
      96b41d65ea50e253de74885f7f741587a766611eb977bf1b10fed82a7ceff036
    real_gba_sp.sav
      5914285dcc3a183114ca62c5faf392ebb7dc034de96d6400bf22dcd08f1efaf9
  interrupts/timer_int_handle_timing_gbc_mode
    timer_int_handle_timing_gbc_mode.gbc
      35be390a9d208a1a2d9ea32a4765adf8dca631341df9421173ebae8a3c05085b
    real_gba_sp.sav
      a51b92f954c5e4b7c42faa50f7eb002da94970ad419339a7f13b88a2a0a0e675
  interrupts/vbl_irq_delay_timer_dmg_mode
    vbl_irq_delay_timer_dmg_mode.gbc
      940990674ded8b42fa8862020038c9ca82a1c2b35283dd8b7924bb6f35ff7f78
    real_gba_sp.sav
      95d453a6ecaea8eb30a2ce8a5ab7fc660ec0609fa47d0526ed020455c1a4d206
  interrupts/vbl_irq_delay_timer_gbc_mode
    vbl_irq_delay_timer_gbc_mode.gbc
      78314241d0eebea72817e260b3aac618e6b7fb5ff951de4b81f4dbbb4fb4aef2
    real_gba_sp.sav
      7460f5c37ed8975605d314aecc17b53040b61aee6183e20782acdb39a9652fcc
  lcd/last_ly_clocks
    last_ly_clocks.gbc
      376fa87c647825b15e629555399da3fb017caf05fc16d3999ea165b84aa0fb34
    real_gba_sp.sav
      775f6bbcc0f44eeeaf3fbf668f840d829fbab55a2906d0075a18ba6234cae299
  lcd/last_ly_ly_change
    last_ly_ly_change.gbc
      1b735d52d781b224f4996eff45e8d629e6e3aec926f8125c69dbdee9d5502575
    real_gba.sav
      f4ae4c1f396d82fb74ea744d1719dc11681dd824fe13f9a9f3be3db33bb2375f
  lcd/lcd_frame_timings/ly_equals_lyc/alt_if_timings_lyc_1_143_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      cbe76fe12273e213d8d82791015f985fff2e992503cdafcc0effd8337a552428
    real_gba_sp.sav
      26e7016ec30350f22b1e7a9d3567bdb67f905c1f05ec5a25f4ce830b8bac8ac7
  lcd/lcd_frame_timings/ly_equals_lyc/alt_if_timings_lyc_1_143_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      5d6e92836994bdbb08a60bd242990f05621afc30859dd057be8a325935a7afb3
    real_gba_sp.sav
      a46bd14573acbf51a3266192c9cce2f85409aafcbd741fce2579d450e180b708
  lcd/lcd_frame_timings/ly_equals_lyc/alt_if_timings_lyc_2_144_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      bf078f16738b7b2b180db4d681db1da41e9a25ac34649529c996defa72fdf5a0
    real_gba_sp.sav
      325c5398a57a1b8bc869e89533d6f57efaef1e1bddc4146614cc230cd16c1475
  lcd/lcd_frame_timings/ly_equals_lyc/alt_if_timings_lyc_2_144_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      dc96ea31263b3d8359945d7ad10f3f85c10a0a8e18bf6bb2532e142cab837f64
    real_gba_sp.sav
      7963d8bd188ea5d7d1a14392df6c3994126c3347ad7d44ddd29eaa45100072ca
  lcd/lcd_frame_timings/ly_equals_lyc/alt_ly_timings_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      700b13bb930b27c6f82b7d48583a495786aa6a8e2b6c43d90daefc61ba3a0995
    real_gba_sp.sav
      60e1af3c4202614ad90a7bf7f3118189a6bd00b516eb3f6caa4ccb199427546c
  lcd/lcd_frame_timings/ly_equals_lyc/alt_ly_timings_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      08ef8f6933b086b869d67ede949fc74a5d252c1c83dff1f850b2fcedac4b0015
    real_gba_sp.sav
      73242e806eaa805dda581590968d1a0e1598d0f67f8cf15822220f1c8b62f365
  lcd/lcd_frame_timings/ly_equals_lyc/if_timings_lyc_0_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      ba9653dd6c76e54608a1c3bb2f42b6ce49e41cdabb1c61726faac68a1364d84c
    real_gba_sp.sav
      42fe1a054b047e9949196ea1b10fdefd90d102df61f6dd5886a47b38b89318d9
  lcd/lcd_frame_timings/ly_equals_lyc/if_timings_lyc_0_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      06bd290071fb75fa3d49ef4d0a1cc7ce7b1626f787f25aaa487964a3e0dde838
    real_gba_sp.sav
      934f5e4968e67d98a4b76eb0173d83a02096b1817aa5978a8c1b1b0c7c5076c9
  lcd/lcd_frame_timings/ly_equals_lyc/if_timings_lyc_152_153_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      47c98f4ddce1db350fa7b3c93c271049e22065e663acef0676ff8f50eeb3fecf
    real_gba_sp.sav
      b4d46f1abb11286a9f5bb70e15feb6f89562011a26256b3a79b90c12cde95e78
  lcd/lcd_frame_timings/ly_equals_lyc/if_timings_lyc_152_153_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      cb2c16bac5c58bd878a4dcc591b08b433bbf6ddeae5201d58045e0404987eb4d
    real_gba_sp.sav
      92258147f2dba8e2c80abe571fd000c56a3cf19107d505bb2e7e7d44aa7cf912
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_0_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      f9332d0c1159e7bef45d8a7e37cfda9b54523c0a546b731d5dd82589f621f62f
    real_gba_sp.sav
      12f50e54cbdec0978ea0aec709ead967da77fcbaf65e06c302d423c630fcf3d3
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_0_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      acb4c535ec855302e5e9d211cef1a2dacab57d74804441e98fa4a081e4aa854c
    real_gba.sav
      656f89ad4879d9fb29834e8e27c261d0206a801a2c720bb49a56884c2867f4d4
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_152_153_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      69e95fe3657bf7dc52186986d8553ae2d0ad99a9c036c94e03da1a31def5f3e4
    real_gba_sp.sav
      d20162d306ad2d03a1d6e472a369eecb904e8e47558a0103e8df65a1404df742
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_152_153_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      338e29e59f057bf6564275550051e372eda16b9e67f4d270f67255f9d3ec7335
    real_gba_sp.sav
      ef145134e03a3a90be799f3f60af8a860d3cd52f3efe38d409e080ec3d90a050
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_1_143_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      b6383bac13b58d3a68f1090dd83ca118986430829cd548dbc9cbd5402906c6a2
    real_gba_sp.sav
      d20162d306ad2d03a1d6e472a369eecb904e8e47558a0103e8df65a1404df742
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_1_143_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      17541a7d80e559f9d81dffbc5413e201d0f73daba89a93160f2cf011ac524d90
    real_gba_sp.sav
      ef145134e03a3a90be799f3f60af8a860d3cd52f3efe38d409e080ec3d90a050
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_2_144_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      bed7a41bb5c7de97398695268eb7d7c11e1cb05c7efcbcd3cf16cd1328a68e8f
    real_gba_sp.sav
      d20162d306ad2d03a1d6e472a369eecb904e8e47558a0103e8df65a1404df742
  lcd/lcd_frame_timings/ly_equals_lyc/ly_timings_lyc_2_144_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      97aa411fe9e1555bbc0f876bd7a9d9bed61178d462abf153695b515457513ebd
    real_gba_sp.sav
      ef145134e03a3a90be799f3f60af8a860d3cd52f3efe38d409e080ec3d90a050
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_0_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      0b45d3a1534486672bf82c88bea1c9da349234469d08b9387407a3d8ef1079ba
    real_gba_sp.sav
      96dde59e01736e82e2258d6141445e0788b453ef28099301d9774cd750d7d94a
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_0_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      acefb128f9f23ab7b5512c19e3451a95d4a4389a4764cb7739c68d5817a2c10a
    real_gba_sp.sav
      e5ff64de2bfdbb34fb4a561cc079a94ab850ab1e829fe4cfd6821cb37c0b1115
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_152_153_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      64687bd11e4d9001bf0b0b9412148553542d419f5ec0d3f4cbb851f40e5d320e
    real_gba_sp.sav
      37bfe007d1820ed5c1a4433c8de991841faa353d55f54e80b57d0f0fd0271490
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_152_153_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      8df76590858e35f7586ed55f276a495c33c7a5a925d67aabd5c6de38b2bff650
    real_gba_sp.sav
      2a001cba9984f483ddaee8cbc724e9cdbc0ad1b2233df20a246f0c08a17ee2e7
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_1_143_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      f4c19b400bcd131d8f2c29a869f404b76afd0b37dc79af0ed91a4b0f26ea3a0b
    real_gba_sp.sav
      52d194920f5fa0e82750d6306ae5d3c63e90df62d21c88102bbbed5a1a0d7318
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_1_143_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      3cbbc555aa64d7ad18f85ce28706d66bcdd005f909c14b65688043ddec4bc0ab
    real_gba_sp.sav
      cc4cfc1273ba52771f3d7943de06c5e963b682b717b646a27f2251881adb6ec4
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_2_144_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      1e009cd7f8d26eac1b8a7219bd15d06ae2fc508102cf91f468f7f9b70b5758ae
    real_gba_sp.sav
      7450db4257fb95ed957a628eab3dec185d4da05d5f0c590cfe1d63a5bc5a9431
  lcd/lcd_frame_timings/ly_equals_lyc/stat_timings_lyc_2_144_gbc_mode
    lcd_frame_timings_gbc_mode.gbc
      07137c1a5f3fb11a38e32f5f05292baa88c325905a0ae07eabd37619a48fa913
    real_gba_sp.sav
      90abc3f0e4fedb97b0b004e97acbabf34bc35167d6985a81542e19261963c639
  lcd/lcd_frame_timings/mode1/mode1_disablestat_dmg_mode
    mode1_disableint_dmg.gbc
      c5a44e99fab8dfa229de5b4ab1b7a5a4afce3f1d53daeb5c944bd491ae6528b3
    real_gba_sp.sav
      3568114d15a12581321805a7394ecf9594582dfcc1d073c33df4239efc3d645c
  lcd/lcd_frame_timings/mode1/mode1_disablestat_end_dmg_mode
    mode1_disableint_dmg.gbc
      d369d0ce417d347771616c2db666deca988b8f60725b0c8bdac9c695cc4a2186
    real_gba_sp.sav
      637b286b2716b0fed44238b8d2d5b74d235278952e4a4b3cd9d69063a38acfdf
  lcd/lcd_frame_timings/mode1/mode1_disablestat_end_gbc_mode
    mode1_disableint_gbc.gbc
      4ab152ec64b088416c9dd824824817d6db42927f966ad3a032f9359c00488e64
    real_gba_sp.sav
      64564871b534457ecb051a7816fc498a15a94d4d7bc27105dcd1bf64dd535454
  lcd/lcd_frame_timings/mode1/mode1_disablestat_gbc_mode
    mode1_disableint_gbc.gbc
      6af374bafe15e3b9d840ba9dcc4a84e7c5a7a4caa95ea9d7fb1094f24599c624
    real_gba_sp.sav
      b1dca407da622c649b9912e61ad55e1e6986368c3ca081d336d6dc1e7354d9d7
  lcd/lcd_frame_timings/mode1/mode1_disablevbl_dmg_mode
    mode1_disableint_dmg.gbc
      ddcb997a799075736281e3374a7e64cb477a4f5efce525d6c0f2d2a4afe574d1
    real_gba_sp.sav
      6564f03e8cbc1816205ebcd2e6809df0c92a3e03b7ba6422df605d8ed1e566ec
  lcd/lcd_frame_timings/mode1/mode1_disablevbl_gbc_mode
    mode1_disableint_gbc.gbc
      2a50c6fc340163290ab1134809452ae4281d29f60edf3d21aeebeeb22d5b03a6
    real_gba_sp.sav
      2fba6968f89c394f7827d9384ca146f0b47ad0d9a950e255826572555ae5812d
  lcd/lcd_frame_timings/mode1/timings_mode1int_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      8ecee094e7d42dcf137847ca5510234fe6aa527e2efed031e8b71a4edbd83125
    real_gba_sp.sav
      ab4c7b49bc9abc2344ec4a82a0e03a20bfb3a320399ff83eece091b46b406dff
  lcd/lcd_frame_timings/mode1/timings_mode1int_gbc_mode
    lcd_frame_timings_dmg_mode.gbc
      40bc41b0d87bd90ca06e7ab5440eb33f1116a08d22140d4fae9497f675816b35
    real_gba_sp.sav
      584c99bc44165f8ae744ee340b7e99da73fa7438e6bd356b19f6b298367b3ba9
  lcd/lcd_frame_timings/mode1/vbl_mode1_lcdoff_dmg_mode
    mode1_disableint_dmg.gbc
      dd355b0d3af2cc3d327a7bb804580878a6460eaaeb703b90b66a095b004c3bfc
    real_gba.sav
      e5931b17bad4ac75a98f90033d86a4e23ee20d2579a1b56552750431985e3754
  lcd/lcd_frame_timings/mode1/vbl_mode1_lcdoff_gbc_mode
    mode1_disableint_gbc.gbc
      24937998098f89319dbd673a879d728cc24bfc2f202b87aa053d161c4ca735e8
    real_gba.sav
      e660d516977b2647f60e7f4bdd20e7b497277226b601beb022a1ce40ecb4f349
  lcd/lcd_frame_timings/mode2/timings_mode2int_ly0_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      ad2154c6e42c115538d6136d1d0b8225d3202761114c83fb8848c6f8a7265440
    real_gba_sp.sav
      5b1a241e98595d61789f164b1e095636ee479875ef44fd008ed747a25c6fa90c
  lcd/lcd_frame_timings/mode2/timings_mode2int_ly0_gbc_mode
    lcd_frame_timings_dmg_mode.gbc
      9ed93ade058016aedd2a1ec1e37cecd13c04f7d4155a4e4b671a670407a676a6
    real_gba_sp.sav
      3d63863eeac55e4c8d0e1dfeba6b555dfe01473f72bbedf885eccac93c2a867d
  lcd/lcd_frame_timings/mode2/timings_mode2int_ly1_dmg_mode
    lcd_frame_timings_dmg_mode.gbc
      ae16d52c3fd5d94535c61c565f26525f427097f4afe501672bec7da00af94af3
    real_gba_sp.sav
      6ca98f639ad720c25cb2219d9af3177745676203228bfb530488be44985c99ad
  lcd/mode2/mode2_oam_timing_spr_dis_dmg_mode
    mode2_timing_spr_dis.gbc
      634bbdc6e19b6c861407f1ec441ed973d28f6c55a13885b3a21faefbc9a9b0bb
    real_gba_sp.sav
      f3fab4f5297e11b8c0298be924eef32672a2476c9ad91e93e9728360c9163272
  lcd/mode2/mode2_oam_timing_spr_dis_gbc_mode
    mode2_timing_spr_dis.gbc
      b27ebd0bafe7a5ffd7d85d076ad27cad8d50e1c497d85c4a484994e950d28460
    real_gba_sp.sav
      e80ede106bc70d346f9bb18f168cbbdb44b846362d0bb3f7bb2f2a4bb15c496f
  lcd/mode2/mode2_oam_timing_spr_en_dmg_mode
    mode2_timing_spr_en.gbc
      e80fa637e84cc779fbdddd1860d43a1edaa9482c6fa269ae9c1dfd35d1ec8561
    real_gba_sp.sav
      f3fab4f5297e11b8c0298be924eef32672a2476c9ad91e93e9728360c9163272
  lcd/mode2/mode2_oam_timing_spr_en_gbc_mode
    mode2_timing_spr_en.gbc
      724baaec83c6defeedc8ac7b43b92d8c659d668ab39c831c70c527b613fd9b01
    real_gba_sp.sav
      e80ede106bc70d346f9bb18f168cbbdb44b846362d0bb3f7bb2f2a4bb15c496f
  lcd/mode2/mode2_read_oam_spr_dis_dmg_mode
    mode2_read_oam_dmg_mode.gbc
      3ef59b153c7fd401246aad12efc930738bd40c8f9dac2a8e23f8b06517499528
    real_gba_sp.sav
      0b1dc2cbfe9866f4882c580409837169cfc94d97af006d8ddabd7642d36c7bd4
  lcd/mode2/mode2_read_oam_spr_dis_gbc_mode
    mode2_read_oam.gbc
      e988e6b23d7703dc8e7df51247d75da2b6330d84cf65b7139230eba0f387777d
    real_gba.sav
      b09fb4645e9a23be477e48afdabaa3b7b168f36169ed297cddffb8c8214dd22a
  lcd/mode2/mode2_read_oam_spr_en_dmg_mode
    mode2_read_oam_dmg_mode_spr_en.gbc
      fb351c8f791ff1a15c54a04b2768ccc2f26cc24be21e35649d5b1bad17e39495
    real_gba_sp.sav
      0b1dc2cbfe9866f4882c580409837169cfc94d97af006d8ddabd7642d36c7bd4
  lcd/mode2/mode2_read_oam_spr_en_gbc_mode
    mode2_read_oam_spr_en.gbc
      ba5da38de91aaa6d3d1caf19d942704067b9103e0d03da24acfc3c933d85f16f
    real_gba.sav
      b09fb4645e9a23be477e48afdabaa3b7b168f36169ed297cddffb8c8214dd22a
  lcd/mode2/mode2_stat_timing_spr_dis_dmg_mode
    mode2_timing_spr_dis.gbc
      6570713911b5a618a6a52bd829afbf155288096c90187c398f2380cebfe0459a
    real_gba_sp.sav
      cdfeebe665615c47e4b208a4acfb16fa1a5ab0dbb0e371a68145fb56d28f69cf
  lcd/mode2/mode2_stat_timing_spr_dis_dmg_mode_8x16
    mode2_timing_spr_dis.gbc
      4d9a1dceb872dc281ff09eb761fa8677cc5d87f1234bccee8df4addfbaadb8f6
    real_gba_sp.sav
      cdfeebe665615c47e4b208a4acfb16fa1a5ab0dbb0e371a68145fb56d28f69cf
  lcd/mode2/mode2_stat_timing_spr_dis_gbc_mode
    mode2_timing_spr_dis.gbc
      11561612861602d40cb5c1a4919a324f3034cb002d5b0e21a0aaf58e0670b50c
    real_gba_sp.sav
      8987b9e0108ff95bd8cc45860deb1d74c66f369690ac497ea892feef7926af4f
  lcd/mode2/mode2_stat_timing_spr_dis_gbc_mode_8x16
    mode2_timing_spr_dis.gbc
      a712935e606a435e2c5b294263f75bb5e0fd6878d67d3b816d49a9188dcae259
    real_gba_sp.sav
      8987b9e0108ff95bd8cc45860deb1d74c66f369690ac497ea892feef7926af4f
  lcd/mode2/mode2_stat_timing_spr_en_dmg_mode
    mode2_timing_spr_en.gbc
      00e2b6d484855cb1b6386c9d8c23e6c37b1e341ad39f14865a1c50025595d853
    real_gba_sp.sav
      cdfeebe665615c47e4b208a4acfb16fa1a5ab0dbb0e371a68145fb56d28f69cf
  lcd/mode2/mode2_stat_timing_spr_en_dmg_mode_8x16
    mode2_timing_spr_en.gbc
      098de592227f433311b6799e3dfa5a3d5a1c0366b796ca16f58d626baf98d382
    real_gba_sp.sav
      cdfeebe665615c47e4b208a4acfb16fa1a5ab0dbb0e371a68145fb56d28f69cf
  lcd/mode2/mode2_stat_timing_spr_en_gbc_mode
    mode2_timing_spr_en.gbc
      09f65fa3ce1390d05a08faf517631b9a1bb5de37f26fd1a05e1f62c897628301
    real_gba_sp.sav
      8987b9e0108ff95bd8cc45860deb1d74c66f369690ac497ea892feef7926af4f
  lcd/mode2/mode2_stat_timing_spr_en_gbc_mode_8x16
    mode2_timing_spr_en.gbc
      3303d2b29b4d9ad33b8fae74c4ba074b1fcd56c5f058b1f7a61b867d6686c59d
    real_gba_sp.sav
      8987b9e0108ff95bd8cc45860deb1d74c66f369690ac497ea892feef7926af4f
  lcd/mode3/mode3_stat_timing_spr_en_gbc_mode_8x16
    mode3_timing_spr_en.gbc
      4ba9a1de0e399135b8ae154f2453c4f288af0f3da12a6d7756465b62564dd927
    real_gba_sp.sav
      95c70bcd4c919fc9c5e124d13774207d113f34b3cfba414564c491bfbf8471bb
  memory/echo_ram_read
    echo_ram_read.gbc
      82984466b1c7146ab647994b95e86ddc336ae60b93f49f88d67fd3dd5361b16f
    real_gba.sav
      6dddd633f78fa11dc6d590d708eca64ac4ff1d36c74fd717bf18c99809c02167
  memory/echo_ram_write
    echo_ram_write.gbc
      df0ed3ceba217e4006f18776d2ac7240f10a1520fd2b421a4b1f21378417d7dc
    real_gba.sav
      a1c9cd78fc3cca974f569c305183ee6077945f51057d2c59b3574c865e59d809
  memory/misc_rw_registers_gb_mode
    misc_rw_registers_gb_mode.gbc
      c4a7d7927255d39ec2ef81b93eff164fd97e0d1c9c8528e8793647530d04ed86
    real_gba_sp.sav
      da09a50da267db9c756a8ef3970efb0411f8481b3d63d264ba15410fdfb6c0f3
  memory/misc_rw_registers_gbc_mode
    misc_rw_registers_gbc_mode.gbc
      bb2aeb9cd25dcdd456d17420663c1a8f9748f65250d92fa9c97e0afc51fb27bc
    real_gba_sp.sav
      d21f6e5b5277b9d20e8b32ff556f87748165f56b97ec608ba6eef620263042f7
  memory/oam_echo_ram_lcd_on
    oam_echo_ram_lcd_on.gbc
      7df9d96f143dfeba7140a32bd0425e0a5748d2ca1205cc085df2fc5cb4d9e2f2
    real_gba.sav
      5a5703a53807f02c1965e3e5a3eeca1187e05643e69843c16420b1092f76dadf
  memory/oam_echo_ram_read
    oam_echo_ram_read.gbc
      e20b6b689dcfbbcc0cd7f8a9395e5ae872ee8ac81b90dea03d0486d2d7b4f5ed
    real_gba.sav
      237575ce19a90cb4d23877dd2396293cbd45bc5ac46d0b4a23499722e34ca895
  memory/oam_echo_ram_read_2
    oam_echo_ram_read_2.gbc
      b6fb2c2632155cbb40b81c2bbd2328f0f77970c7571d7b492b160a33e81d4b83
    real_gba.sav
      c7e18e5d4328c1688ee5e863251e56a65d80a141d8ecef3a1dbb206dacf5232c
  memory/oam_echo_ram_read_gbc_in_dmg_mode
    oam_echo_ram_read_gbc_dmg_mode.gbc
      9cb301d69b0e00c4905332dc4fffdb9e8ad750638ee36cbbd905010f17486fc6
    real_gba.sav
      237575ce19a90cb4d23877dd2396293cbd45bc5ac46d0b4a23499722e34ca895
  memory/timer_read_write_registers
    timer_rw_regs.gbc
      8f1fff84ec4142f3bf81c74c859a82ce8a5d0882ab8c781201841810765835a4
    real_gba_sp.sav
      3639753227be8834844c2af968b62ea9665e6750dbb6a1de47a9f9a66e22b035
  serial/sc_change_freq_gbc
    sc_change_freq_gbc.gbc
      86b16e3e51008afe7b1d1651c755c56e3116dff6521210b1af99c467aa410631
    real_gba_sp.sav
      2e066b5ecdf40353d0ca0fae132c7a753f145f5681a69c93e091ce10fb32fb76
  serial/sio_irq_delay
    sio_irq_delay.gbc
      3a188bbe24fd2d5f4d9996d201021dcd6956b78c7bd4eba59d1a01f659b3819d
    real_gba_sp.sav
      54c01e288c955a72c945965131a9d344d8a33dd0c65f474dbf89859639f249d3
  timers/div_reset_65k
    div_reset_65k.gbc
      fb5a3c6f0583b832487e07eba3734aae05b684857a1c5f5ccd20fc338d127c23
    real_gba_sp.sav
      b1e0c3700efdfc9b7c50e9736236ff9c4a2bacab2f0c7c8bc26f17fe369add6d
  timers/div_reset_div
    div_reset_div.gbc
      489e70de04b29c10411d45f5743f9024417bcc37db28314c54794d4abc26e889
    real_gba_sp.sav
      e550cd8bf02c3d1ab6693c1284eb25f11f6dd9213e3009c1e7bb7ed048909f71
  timers/div_reset_serial
    div_reset_serial.gbc
      894f4e5d94fea1cee57778311a23bd7bd8699dd091e1d5c8673be5d9f8c8869a
    real_gba_sp.sav
      eb31239dc50bd33a694208f7280c4c456a025879373b60b64c3a778375a75313
  timers/div_reset_timing
    div_timing_test.gbc
      24de06abf786e1ea9106a2adcb46df0ceb4d0f49fd3087022a6791af66f50d3d
    real_gba_sp.sav
      4a6311493a3246ab168399aeb3023a1b716866a09e1157f4b8d9687073f57945
  timers/div_reset_when_inc
    div_reset_when_inc.gbc
      1d3f1675df9c2f47e6fc4fa2d10a41efd65b1d755bb5d6c60025c127f077ffb3
    real_gba_sp.sav
      7763bef47b4c26c6b30856caeac5b1e7e5da273f210cdd40e9bc2d7577d31ec4
  timers/div_resets_tima_16k
    div_resets_tima_16k.gbc
      4edbe526951f11dcd3a647607746e8a068b7b5ef08e91a29faf9dd86b7e50abf
    real_gba_sp.sav
      3d1b3e8375cb6ef96acc3990bc58a9d1e1675bb26dd76d903737c5ff00738bf6
  timers/div_resets_tima_262k
    div_resets_tima_262k.gbc
      fe20f3959503394a7364b6321a4806252f48e23f70d13120d10360fca1d736c1
    real_gba_sp.sav
      36b03dde8e81c3522bbd01493666946aee218df85b95e94bca140ebf646b72a7
  timers/div_resets_tima_4k
    div_resets_tima_4k.gbc
      687707c6b30ae99ca9e72101ddf6f9bf619149897971d0dbe0802c04a53dbf87
    real_gba_sp.sav
      14800d7c50fec7353d307445a69988303f36eeda88ff536e4c522799abf1dad2
  timers/div_resets_tima_4k_2
    div_resets_tima_4k_2.gbc
      2d200864b3d976c06642ecf35c492a3ab29c7a363fb4b7d9edd7cb47f23685ff
    real_gba_sp.sav
      de477a87b84f111596289a4e919d1715c8dab3a64a9f30c53d6d5bd620aed142
  timers/div_resets_tima_65k
    div_resets_tima_65k.gbc
      b25de361f1dc482db5e5e985cfe17bf1f503ba9801fdb09004722b9aa439eef1
    real_gba_sp.sav
      3faaabe51fa575f34847776917590bd87bfc55a6e02bcfdf9a63b1335ae5f960
  timers/div_resets_timer
    div_resets_timer.gbc
      4b4da470170cfa8a2f04ebfdabedf48d31e4d6ba902d9cc0284010e9daeb7032
    real_gba_sp.sav
      8740a71494fa13c0b147ac94ad95b42798106068b68780ca89c10eedc891574f
  timers/div_resets_timer_overflow
    div_resets_timer_overflow.gbc
      9466a2f8dda3b6eb0f68b568f100a524a56de892f722ac28f0eb864bb4bb8f0a
    real_gba_sp.sav
      f2c8486decd8d66e94ae3a73e8b09dbce522e77463474bd7abd1345e2832405a
  timers/sys_clocks_init_dmg_mode
    sys_clocks_init.gbc
      cf11e3a2a7d1a46b3b131c4634279fcd561e5f7189a064a9e4e61b89552a301c
    real_gba.sav
      6f6071b6193358f4ca7a631b7f2d01238ed6e4c3bb0484f02907925236a70662
  timers/sys_clocks_init_gbc_mode
    sys_clocks_init_gbc_mode.gbc
      e826a0e44387bfced93960935901c698d39666332ab83e6d8d061ab2be074042
    real_gba.sav
      94bebc80ccd8fa14b015cd83237fded85e20a27734d63474dde972e19b1116e3
  timers/tac_set_disabled
    tac_set_disable.gbc
      c243135a6e2d8990d53f096677acacd3a645a9dbbf5f9fa7543b1feb4f077a44
    real_gba.sav
      476ff0a529f3e3d0332fe8dff4c9a311c2aabe15593bbd535e8be51574fe7c5f
  timers/tac_set_enabled
    tac_set_enabled.gbc
      5d6aebf44655984a0434c4322b3b719fe1c39ea552c711e76493ecf2f835cce0
    real_gba.sav
      3535f3867601428a9e7a415d1bdae7b26586f22fbbaa3ebc43116df293a02806
  timers/tac_set_everything
    tac_set_everything.gbc
      fc86586c1f10bf7f972d5b2271adbaa525022e9b72c0fcacb20c74da9d797763
    real_gba.sav
      abe2ac1653e503473c0caa0772e0ce9c5ef6dca88dbcc9722fda4467ed3541f5
  timers/tac_set_timer_disabled
    tac_set_timer_disabled.gbc
      1a9636e04a495febbd2ce1080772db651a337a51506c972ace5985c066b84300
    real_gba_sp_different_from_gbc.sav
      9f7dc4564e0c40a4940e63249f5bd38d893c175b8fbac806e52b1a57290606c7
  timers/tac_set_timer_disabled_2
    tac_set_timer_disabled_2.gbc
      6a9dd5b300240f6539b31fb9b4fc983a5d6d7b1ff52325ac968f984798f36dee
    real_gba_sp.sav
      ce9b940928574d51d3e97799c59523baf35bc4936b2cb73b80700fe9710509e8
  timers/tac_set_when_inc_1024
    tac_set_when_inc_1024.gbc
      ebef902a07d29be9c2eb2751d017d1c967421accc3b6260bc487c85703d80071
    real_gba_sp.sav
      f6b9f000aa6a95f694be217db92ede58241a11ab0ea5e99283d506bab4d75f1b
  timers/tac_set_when_inc_16
    tac_set_when_inc_16.gbc
      3ba89da0fa9a2db75ac8e48f6a8c4e576f281070c1760f884f70cacd4d681d57
    real_gba_sp.sav
      ce7e33061b9005efc61c69e72301495cea97b2b845eaf91bbe6534c185728a05
  timers/tac_set_when_inc_256
    tac_set_when_inc_256.gbc
      64acb8706975cfc1481f0fe1e1d3c81f8bdae8d81031434c1a52e5600daf5e3d
    real_gba_sp.sav
      aa892e5f8d58b57d0cca5628b6220922d59ac91ac82e66219336a20d83576d8e
  timers/tac_set_when_inc_64
    tac_set_when_inc_64.gbc
      21ebd0d0b84d567deb2e682e8b7e204d9def06a967834102759c44e8eb0d4060
    real_gba_sp.sav
      2067f35319db61e628501a973c681b9c69877c11b98ba6d1ab9f10c2ba6b6bf9
  timers/tima_manual_overflow_fail
    tima_set_weird.gbc
      0ac7e191b91322d1d8baced0f2636393acab6420954cb919ca2d9ef4bea8f6f7
    real_gba_sp.sav
      25fb7d41fe8c1280360b466c35a1f862e1d6e3ea5d597f5d31b980c358bbe82b
  timers/tima_set
    tima_set.gbc
      3febb27e8c31b9aeae75e1cea77ac1007e701f60e0f5d9b120a7134c64e61432
    real_gba_sp.sav
      28d4e10a176c5aa787ec773ea73ec2685d01339a1a209b52454da30a7929b2f4
  timers/tima_set_when_inc
    tima_set_when_inc.gbc
      b481be0bc55b232906dc28fda44a418118db5e0757fd7a56ff1417b0f9e3e1f7
    real_gba_sp.sav
      81089d3322247ad086131311597b1c54b061c63b400e887cf14daa288384c188
  timers/tima_tma_div_set_range_64
    tima_tma_div_set_range_64.gbc
      f9be71c6cc5155d83a710f85fe1e502efdee87416142d0e134df947e1938a72e
    real_gba_sp.sav
      0a9b32ba540f558a10e483567094d485814152c172e4b93c297bdf9ed7c809db
  timers/timer_init
    timer_init.gbc
      2911f43b9caa517b4a901609b7168e31593e00728c6a54f9ab06419d42cda5a0
    real_gba_sp.sav
      eed674aa5aa7da5d99aac9ad92d285f3c0f077b4a7010f097a6aff78a2480f17
  timers/timer_irq_delay
    timer_irq_delay.gbc
      e31656818997cf5afaeeeaa6bba1b0521aace0383bbcf07cd1dfdb81cdae0b34
    real_gba_sp.sav
      fecf332a77bb8a0cd45b9fdf2688cf067a313203732685beb6d8659af77bd488
  timers/timer_irq_delay_disable_irq
    timer_irq_delay_disable_irq.gbc
      77306d91ce4a4ceeb45b13bebe92f301da35da2b68bc16a9c031b27968b3d0a1
    real_gba_sp.sav
      f47284c814fa9d8ce5b40139d55bfb813b52df5242a6ff4a918b4c7b8c9412fb
  timers/timer_irq_delay_if_tima
    timer_irq_delay_if_tima.gbc
      45f564db699719552c2f07ded66bd9dc3bb0d28aaffbbb7421deb1a0857d5244
    real_gba_sp.sav
      f98067954acd7228464fef15a7e39b82cbd6819f25daff64ba0642425781b216
  timers/timer_reset_2
    timer_reset_2.gbc
      538b57933e6f7f89b54c832d3a7f15ee3e7c54834d924e3534a252ba4ad18654
    real_gba_sp.sav
      ebddbf4afbd4fdfd261d0c6b40aa38a9ce69a844d84fe5262859d8332dd86b3d
  timers/timer_reset_test
    timer_reset_test.gbc
      3bb097c32eb5438d864bda85cd10508ac5435a7fb62b667efc8bddcbfb1952c5
    real_gba_sp.sav
      67c4fc13cef6b1ebb5eae95bbe67dc5efa9cb5f1e3977b2386e3a9773e2a29b1
  timers/timer_timing
    timer_timing_test.gbc
      3c5af1a8ad0945c06a75cef80a5afaee02fa07092fd02ad5052b7cffe26e1339
    real_gba_sp.sav
      6c9b2362c2a32b0aafc4f869d4e7079d9e8bf492915013bc39fb52c4321228c1
  timers/tma_set
    tma_set.gbc
      efcc29d80e9db2e05de3c424094ab3458127081599851ee40cac373436c5cfd0
    real_gba_sp.sav
      86555e1662dfa9819a3c655ec72c8efbf0b170f5585153ad656e1a45664f8145)

# What a ROM needs besides, by its directory with "/" as "_".
#
# Presses, at clocks from the $0100 handoff. These ROMs wait in STOP, or
# at a prompt, for a button:
#   - corrupted_stop, dma_halt_stop_speedchange: any time after the ROM
#     has stopped; the time is not in the result.
#   - hdma_halt: the clock the STOP ends sets the LY the ROM then records,
#     so the press is timed to give the $46 of the author's own press, a
#     choice of the run and not a measurement; the other 13 bytes are.
#   - speed_change_cancel, the dump taken with the button held: from the
#     start, so that it is down when STOP runs.
#   - joy_interrupt_manual_delay: any time; the ROM raises the interrupt
#     itself, in a write to P1 with the button held.
set(gb_gbc_hw_cpu_corrupted_stop
  INPUTS 8000000:a:press 8100000:a:release)
set(gb_gbc_hw_dma_dma_halt_stop_speedchange
  INPUTS 8000000:a:press 8100000:a:release)
set(gb_gbc_hw_dma_hdma_halt
  INPUTS 4018400:a:press 4118400:a:release)
set(gb_gbc_hw_interrupts_joy_interrupt_manual_delay
  INPUTS 8000000:a:press 8100000:a:release)
# Three dumps are of the whole 128 KiB chip, where the ROM writes only its
# first bytes and the rest is what the chip held: the bytes the ROM's
# source writes.
list(APPEND gb_gbc_hw_cpu_corrupted_stop BATTERY_BYTES 5)
set(gb_gbc_hw_serial_sc_change_freq_gbc BATTERY_BYTES 4100)
set(gb_gbc_hw_timers_timer_reset_2 BATTERY_BYTES 644)

# The ROMs that take longer than 400 frames, with what they are given: they
# end by frame 523, 1,037 and 1,295 (measured within 4 frames).
set(gb_gbc_hw_600
  lcd/mode2/mode2_oam_timing_spr_dis_dmg_mode
  lcd/mode2/mode2_oam_timing_spr_en_dmg_mode
  lcd/mode2/mode2_stat_timing_spr_dis_dmg_mode
  lcd/mode2/mode2_stat_timing_spr_dis_dmg_mode_8x16
  lcd/mode2/mode2_stat_timing_spr_en_dmg_mode
  lcd/mode2/mode2_stat_timing_spr_en_dmg_mode_8x16)
set(gb_gbc_hw_1100
  lcd/mode2/mode2_oam_timing_spr_dis_gbc_mode
  lcd/mode2/mode2_oam_timing_spr_en_gbc_mode
  lcd/mode2/mode2_stat_timing_spr_dis_gbc_mode
  lcd/mode2/mode2_stat_timing_spr_dis_gbc_mode_8x16
  lcd/mode2/mode2_stat_timing_spr_en_gbc_mode
  lcd/mode2/mode2_stat_timing_spr_en_gbc_mode_8x16)
set(gb_gbc_hw_1400
  lcd/mode3/mode3_stat_timing_spr_en_gbc_mode_8x16)
# The held-out rows that a change of these tests made gate ones.
set(gb_gbc_hw_was_held_out ${gb_gbc_hw_600} ${gb_gbc_hw_1100}
  ${gb_gbc_hw_1400} interrupts/joy_interrupt_manual_delay)

set(gb_gbc_hw_known_fail
  cpu/speed_change_timing_fine
  dma/dma_valid_sources_dmg_mode
  dma/dma_valid_sources_gbc_mode
  dma/hdma_valid_sources
  interrupts/joy_interrupt_manual_delay
  lcd/lcd_frame_timings/mode1/mode1_disablestat_end_dmg_mode
  lcd/lcd_frame_timings/mode1/mode1_disablestat_end_gbc_mode
  serial/sc_change_freq_gbc
  serial/sio_irq_delay
  timers/tac_set_timer_disabled
  timers/tac_set_when_inc_1024
  timers/tac_set_when_inc_16
  timers/tac_set_when_inc_256
  timers/tac_set_when_inc_64)

set(gb_gbc_hw_files "")
set(rows ${gb_gbc_hw_rows})
while(rows)
  list(POP_FRONT rows dir rom rom_sha256 dump dump_sha256)
  # speed_change_cancel's ROM has two rows.
  if(NOT "${dir}/${rom}" IN_LIST gb_gbc_hw_files)
    list(APPEND gb_gbc_hw_files "${dir}/${rom}" ${rom_sha256})
  endif()
  list(APPEND gb_gbc_hw_files "${dir}/${dump}" ${dump_sha256})
endwhile()
gb_rom_source(gbc-hw-tests
  URL https://raw.githubusercontent.com/AntonioND/gbc-hw-tests/631e60000c885154a8526df0b148847f9c34ce42
  FILES ${gb_gbc_hw_files})

set(rows ${gb_gbc_hw_rows})
while(rows)
  list(POP_FRONT rows dir rom rom_sha256 dump dump_sha256)
  string(REPLACE "/" "_" id "${dir}")
  string(REPLACE "_" "-" name "${id}")
  set(options ${gb_gbc_hw_${id}})
  if(dump STREQUAL "real_gba.sav")
    string(APPEND name "-gba")
  else()
    string(APPEND name "-gba-sp")
  endif()
  if(dump MATCHES "_(not_)?pressed\\.sav$")
    if(CMAKE_MATCH_1)
      string(APPEND name "-not-pressed")
    else()
      string(APPEND name "-pressed")
      list(APPEND options INPUTS 0:a:press)
    endif()
  endif()
  if(dir IN_LIST gb_gbc_hw_known_fail)
    list(APPEND options EXPECT fail)
  endif()
  set(role gate)
  if(NOT dump STREQUAL "real_gba.sav" AND dir MATCHES
     "^(interrupts|lcd/mode2|lcd/mode3|lcd/lcd_frame_timings/ly_equals_lyc)/"
     AND NOT dir IN_LIST gb_gbc_hw_was_held_out)
    set(role held-out)
  endif()
  set(frames 400)
  foreach(more 600 1100 1400)
    if(dir IN_LIST gb_gbc_hw_${more})
      set(frames ${more})
    endif()
  endforeach()
  gb_rom_test(gbc-hw-${name} PHASE 16
    SOURCE gbc-hw-tests MODEL agb-a
    ROM ${dir}/${rom}
    DETECTOR battery-ram STOP frame BUDGET_FRAMES ${frames}
    BATTERY ${dir}/${dump}
    ${options}
    LABELS ${role} model-agb-a)
endwhile()

# The failures pinned to their bytes.
set_tests_properties(gbc-hw-dma-dma-valid-sources-dmg-mode-gba
  gbc-hw-dma-dma-valid-sources-gbc-mode-gba
  PROPERTIES PASS_REGULAR_EXPRESSION
  "battery: 32 of 260 bytes differ, first at .00080: .FF, expected .A0")
set_tests_properties(gbc-hw-dma-hdma-valid-sources-gba
  PROPERTIES PASS_REGULAR_EXPRESSION
  "battery: 64 of 148 bytes differ, first at .00050: .3E, expected .06")
set_tests_properties(gbc-hw-interrupts-joy-interrupt-manual-delay-gba-sp
  PROPERTIES PASS_REGULAR_EXPRESSION
  "battery: 1 of 5 bytes differ, first at .00000: .00, expected .30")
set_tests_properties(gbc-hw-cpu-speed-change-timing-fine-gba-sp
  PROPERTIES PASS_REGULAR_EXPRESSION
  "battery: 2 of 8 bytes differ, first at .00001: .F5, expected .F6")
set_tests_properties(gbc-hw-timers-tac-set-timer-disabled-gba-sp
  PROPERTIES PASS_REGULAR_EXPRESSION
  "battery: 20 of 260 bytes differ, first at .00028: .01, expected .00")
set_tests_properties(gbc-hw-timers-tac-set-when-inc-16-gba-sp
  gbc-hw-timers-tac-set-when-inc-64-gba-sp
  gbc-hw-timers-tac-set-when-inc-256-gba-sp
  gbc-hw-timers-tac-set-when-inc-1024-gba-sp
  PROPERTIES PASS_REGULAR_EXPRESSION
  "battery: 12 of 1028 bytes differ, first at .00028: .01, expected .00")
