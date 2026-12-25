import sys
out = open(sys.argv[1], 'w')
for a in sys.argv[2:]:
    name, path = a.split('='); d = open(path, 'rb').read()
    out.write(f'extern const unsigned char {name}[];extern const unsigned {name}_len;const unsigned {name}_len={len(d)};const unsigned char {name}[]={{')
    out.write(','.join(map(str, d)) + '};\n')
