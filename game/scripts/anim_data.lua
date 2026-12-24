-- создано tools/anims.py: события парных казней и скорости ходьбы
return {
  D = 0.6,
  exec = {
    knife1 = { len = 2.3, ev = { {0.42, 'stab'}, {0.8, 'stab'}, {0.98, 'slash'}, {2.2, 'thud'} } },
    knife2 = { len = 3.6, ev = { {0.55, 'stab'}, {0.92, 'stab'}, {1.24, 'stab'}, {2.0, 'slash'}, {2.1, 'spray'}, {3.5, 'thud'} } },
    knife3 = { len = 5.5, ev = { {0.42, 'slash'}, {0.5, 'spray'}, {1.6, 'saw'}, {1.9, 'saw'}, {2.2, 'saw'}, {2.5, 'saw'}, {2.8, 'saw'}, {3.1, 'saw'}, {3.45, 'cut:head:hold'}, {4.85, 'thud'}, {5.1, 'release'} } },
    pipe1 = { len = 2.3, ev = { {0.52, 'crack'}, {1.45, 'crack'}, {2.0, 'thud'} } },
    pipe2 = { len = 3.3, ev = { {0.5, 'crack'}, {1.28, 'crack'}, {2.08, 'crack'}, {2.1, 'spray'}, {2.6, 'thud'} } },
    pipe3 = { len = 5.3, ev = { {0.5, 'gurgle'}, {1.3, 'gurgle'}, {2.4, 'thud'}, {2.95, 'crack'}, {3.0, 'spray'}, {3.55, 'crack'}, {3.6, 'spray'}, {4.1, 'smash'} } },
    axe1 = { len = 2.3, ev = { {0.56, 'chop'}, {0.6, 'spray'}, {1.2, 'slash'}, {1.75, 'thud'} } },
    axe2 = { len = 3.3, ev = { {0.56, 'cut:arm_r'}, {0.6, 'spray'}, {1.6, 'chop'}, {1.65, 'spray'}, {2.35, 'slash'}, {2.95, 'thud'} } },
    axe3 = { len = 4.8, ev = { {0.56, 'cut:arm_r'}, {0.6, 'spray'}, {1.5, 'cut:arm_l'}, {1.55, 'spray'}, {2.0, 'knees'}, {3.18, 'cut:head'}, {3.2, 'fountain'}, {4.45, 'thud'} } },
    wire1 = { len = 3.2, ev = { {0.55, 'gurgle'}, {1.4, 'gurgle'}, {2.2, 'knees'}, {3.15, 'thud'} } },
    wire2 = { len = 4.2, ev = { {0.55, 'gurgle'}, {1.4, 'gurgle'}, {2.0, 'crack'}, {3.32, 'crack'}, {4.15, 'thud'} } },
    wire3 = { len = 5.0, ev = { {0.55, 'gurgle'}, {1.2, 'gurgle'}, {1.9, 'knees'}, {2.2, 'saw'}, {2.5, 'saw'}, {2.8, 'spray'}, {3.1, 'saw'}, {3.55, 'cut:head'}, {3.6, 'fountain'}, {4.7, 'thud'} } },
    pistol1 = { len = 1.8, ev = { {0.71, 'shot'}, {0.72, 'smash'}, {1.55, 'thud'} } },
  },
}
