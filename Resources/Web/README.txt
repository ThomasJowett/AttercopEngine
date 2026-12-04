Double-clicking Editor.html won't work: browsers don't run a page like this from a
file, so the folder has to be served by a web server. Python's built-in one is enough.

1. Open a terminal (Command Prompt or PowerShell on Windows) in this folder.
2. Start a server:

     macOS and Linux:   python3 -m http.server 8000
     Windows:           py -m http.server 8000

   If Python isn't installed, get it from https://www.python.org/downloads/
   (on Windows, the installer adds the "py" command).
3. Open http://localhost:8000/Editor.html in your browser.
4. Press Ctrl+C in the terminal to stop the server when you're done.

Any other static file server works too, for example "npx http-server -p 8000".

More: https://thomasjowett.github.io/AttercopEngine/getting-started/
