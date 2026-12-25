"""icon.py IN.png OUT.png SIZE: a smaller icon."""
import sys
from PIL import Image
Image.open(sys.argv[1]).convert('RGBA').resize((int(sys.argv[3]),) * 2, Image.LANCZOS).save(sys.argv[2], optimize=True)
