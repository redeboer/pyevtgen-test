"""Configuration for the Sphinx documentation builder."""

from importlib.metadata import version as get_version

ORGANIZATION = "redeboer"
REPO_NAME = "pyevtgen-test"
PACKAGE = "pyevtgen"
SITE_URL = f"https://{ORGANIZATION}.github.io/{REPO_NAME}"

release = get_version(PACKAGE)
version = release

author = "Common Partial Wave Analysis"
autodoc_default_options = {
    "members": True,
    "show-inheritance": True,
    "undoc-members": True,
}
autodoc_member_order = "bysource"
codeautolink_concat_default = True
copybutton_prompt_is_regexp = True
copybutton_prompt_text = r">>> |\.\.\. "
exclude_patterns = ["**.ipynb_checkpoints", "*build", "examples", "marimo"]
extensions = [
    "jupyterlite_sphinx",
    "myst_nb",
    "sphinx.ext.autodoc",
    "sphinx.ext.intersphinx",
    "sphinx.ext.mathjax",
    "sphinx.ext.napoleon",
    "sphinx_codeautolink",
    "sphinx_copybutton",
]
html_context = {
    "doc_path": "docs",
    "github_repo": REPO_NAME,
    "github_user": ORGANIZATION,
    "github_version": "main",
}
html_show_sourcelink = False
html_show_sphinx = False
html_theme = "pydata_sphinx_theme"
html_theme_options = {
    # The published site lists the versions of all deployed tags
    "check_switcher": False,
    "icon_links": [
        {
            "icon": "fa-brands fa-github",
            "name": "GitHub",
            "url": f"https://github.com/{ORGANIZATION}/{REPO_NAME}",
        },
    ],
    "navbar_end": ["version-switcher", "theme-switcher", "navbar-icon-links"],
    "show_nav_level": 2,
    "show_toc_level": 2,
    "switcher": {"json_url": f"{SITE_URL}/versions.json", "version_match": release},
    "use_edit_page_button": True,
}
html_title = PACKAGE
intersphinx_mapping = {
    "matplotlib": ("https://matplotlib.org/stable", None),
    "numpy": ("https://numpy.org/doc/stable", None),
    "pandas": ("https://pandas.pydata.org/docs", None),
    "python": ("https://docs.python.org/3", None),
}
jupyterlite_contents = ["examples"]
jupyterlite_silence = True
myst_enable_extensions = ["colon_fence", "dollarmath", "smartquotes"]
myst_heading_anchors = 3
nb_execution_mode = "cache"
nb_execution_raise_on_error = True
nb_execution_show_tb = True
nb_execution_timeout = -1
nb_output_stderr = "remove"
project = PACKAGE
