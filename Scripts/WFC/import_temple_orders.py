"""Import only the four multi-court architectural pieces."""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_import import install_group


from _temple_bounds import ORDERS, check_order

install_group(ORDERS,check_order)
