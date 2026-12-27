This project contains software to run an environmental monitor for a boat
and send the data over a mobile modem to an MQTT broker. The project is
in three parts: an electronics design; software that runs on an embedded
microcontroller on the boat; and software that runs in the cloud to receive
and display the data from the boat.

Top level folders in the repository contain:

- "Electronics" contains a KiCad (https://www.kicad.org/) schematic
  drawing of the project electronics.
- "DeviceSoftware" contains the software for the embedded micro-controller
  that is installed on the boat.
- "VisualisationCode" contains the software for receiving data from
  the boat micro-controller and displaying it.
  