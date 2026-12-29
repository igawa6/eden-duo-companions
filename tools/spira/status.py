"""Only expose rows actually drawn on the current formation page."""

def party_widgets(area):
    for count in (1, 2, 3):
        height = 325 if count == 1 else 579
        for row in range(count):
            top = height * row // count
            bottom = height * (row+1) // count
            area((43, 253+top, 1154, bottom-top), 'member', row,
                 binding='members', match=count)
    area((43, 157, 256, 96), 'member', -1, binding='members', match=4)
    for panel in range(3):
        area((300+188*panel, 157, 186, 96), 'profile', panel, 'profile')
    for i in range(2):
        area((43+818*i, 838, 336, 102), 'modes', 2*i-1, 'modes')
