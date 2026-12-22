"""Linear grayscale, metal fraction, roughness and radiance multiplier.
Keep the original FBX slot IDs so existing material references survive reimport.
"""
FINISHES = {
    "Porcelain": (.76, .22, .34, .12),
    "Pearl": (.49, .38, .37, .13),
    "Alloy": (.56, .64, .29, .12),
    "Gunmetal": (.155, .68, .40, .23),
    "Carbon": (.024, .38, .46, .09),
    "Copper": (.305, .79, .25, .12),
    "Photovoltaic": (.043, .54, .22, .11),
    "IceLight": (1., .05, .27, 2.5),
    "Beacon": (1., .05, .26, 5.0),
    "Cabin": (.92, .05, .28, 1.7),
    "Glazing": (.72, .0, .08, .0),
}
