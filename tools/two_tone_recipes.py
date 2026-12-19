"""What is white in each two-tone logo that the automatic split gets wrong, for two_tone_logos.py.

Keys are the station's name hash as in the logo's file name (pod_<n>.png is the number as eight hex digits).
"""
# Each rule gets the picture's values (0..1) and says which pixels are white. L brightness, S colourfulness, M the
# strongest channel, hue(a, b) a range of hues in degrees, box(x0, y0, x1, y1) a part of the square logo.
R = {
    # Radio ON-U: the black and white middle only, without the red, yellow and green stripes
    '2d31ab60': lambda f: (f['S'] < 0.25) & (f['L'] > 0.55),
    # Emotion: the white letters, and the red heart that stands for the m
    '6c585bec': lambda f: ((f['S'] < 0.3) & (f['L'] > 0.75)) | f['fill'](f['M'] < 0.4, 0.207, 0.5) | f['fill'](f['M'] < 0.4, 0.387, 0.5),
    # Cocoteo: shells, flesh and letters, on a pink and lilac background
    'a9a65866': lambda f: (f['L'] > 0.80) | (f['hue'](8, 48) & (f['L'] > 0.2) & (f['S'] > 0.15)) | (f['hue'](140, 200) & (f['S'] > 0.2)),
    # Thrillbilly: the cream outlines and words
    'fd094486': lambda f: f['box'](0, 0.26, 1, 0.70) & (((f['S'] < 0.40) & (f['L'] > 0.65)) | (f['hue'](350, 14) & (f['S'] > 0.5) & (f['L'] > 0.3))),
    # Custom Radio: the word, and the palms against the sky
    'custom': lambda f: ((f['y'] > 0.34) & (f['y'] < 0.69) & (f['r'] > 0.96) & ((f['b'] < 0.5) | (f['g'] < 0.16))) | ((f['y'] < 0.34) & (f['L'] < 0.22)),
    # Final Act: the letters, with the blood that lies on them
    '0000000c': lambda f: f['box'](0, 0, 1, 1) & (f['L'] > 0.5),
    # Fuck Marry Murder: the pink words
    '0000000e': lambda f: f['box'](0, 0, 1, 1) & (((f['S'] > 0.3) & f['hue'](300, 350)) | (f['box'](0.2, 0.02, 1, 0.45) & (f['L'] > 0.93))),
    # The Sniper of La Perle: the lit parts of the cover
    '00000018': lambda f: f['box'](0, 0, 1, 1) & (f['M'] > 0.45),
}
# Vice City True Stories: the cover only, without the soft rim the round badge adds
R['0000000b'] = lambda f: f['box'](0, 0, 1, 1) & (f['L'] < f['otsu'](f['L']))
def vrock(f):
    # V-Rock: the word and the vulture, and the black V behind them, kept a line's width away from both
    art = (f['L'] > 0.2) & ~(f['hue'](345, 10) & (f['S'] > 0.38) & (f['L'] < 0.5))
    d = f['tri'](0.10, 0.215, 0.90, 0.215, 0.498, 0.95)
    return art | ((f['M'] < 0.3) & (d > -0.01) & (d < 0.05) & ~f['grow'](f['solid'](art), 0.03))
R['c93a6878'] = vrock
def vicecity(f):
    # Vice City FM: the name, and the outline of the blue triangle behind it, kept a line's width away from the name
    blue = f['hue'](180, 225) & (f['S'] > 0.4)
    dark = f['L'] < 0.25
    wall = dark | blue | ((f['S'] < 0.25) & (f['L'] > 0.75))
    # the letters are white all through, their black shadow left out: all that is not shadow or blue, and that the
    # pink background, poured in from three sides, cannot reach
    def letters(seal):
        w = f['grow'](wall, seal) if seal else wall
        back = f['fill'](w, 0.03, 0.03, 1) | f['fill'](w, 0.03, 0.97, 1) | f['fill'](w, 0.97, 0.5, 1)
        return ~(dark | blue | (f['grow'](back, seal) if seal else back))
    art = letters(0)
    for seal in (0.004, 0.008, 0.012):
        # a small or soft logo has gaps in the letters' outline, which let the background in: sealed, a little at a time
        if art.mean() > (0.15 if f['shape'] == 'round' else 0.24): break  # the letters cover about 0.19 and 0.29
        art = letters(seal)
    d = f['tri'](0.755, 0.055, 0.92, 0.955, 0.07, 0.615)
    return art | (f['hue'](180, 225) & (f['S'] > 0.4) & (d > 0) & (d < 0.035) & ~f['grow'](f['solid'](art), 0.025))
R['f7aa5da0'] = vicecity
CLEAN = {}
# Round badges: how far the art reaches towards the rim (1 = touches it), and the most it may grow
FILL = {}
# Round badges: art moved right and down by these fractions of the badge, where it looks off centre though its outline is centred
NUDGE = {
    'f7aa5da0': (-0.025, 0),  # Vice City FM: the triangle pulls it right
    '0d1d1def': (0, 0.025),  # Leonida Jazz Radio
    'f3992334': (0, 0.025),  # Afro Bank FM
    'f2082835': (0, 0.025),  # Back Country Radio
    '5869fb39': (0, 0.025),  # The Chamber
    'cbc02b72': (0, 0.025),  # Dirty South Classics
    'c93a6878': (0, 0.025),  # V-Rock
}
NUDGE['914c61b6'] = (0, 0.035)  # The Vault Radio
# Round badges: grown by this much more, about the middle, before the nudge
GROW = {'914c61b6': 1.07}
