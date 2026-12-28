"""Build Garden's second art pass in an independent map."""
from pathlib import Path
import runpy
runpy.run_path(str(Path(__file__).with_name('garden.py')),init_globals={'ATELIER':True})
