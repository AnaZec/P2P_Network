# P2P_Network

Implementation of a simple protocol for file sharing on a peer-to-peer network. The solution to the problem of server overload and bottlenecks in a centralized network is achieved here by dividing the file into segments. After receiving a segment, each computer becomes a server from which that segment can be transferred—thus distributing the load. However, the network still has one centralized server that coordinates the transfer of segments.

Requirements:

Divide each file into 16KB segments and calculate a checksum for each segment. Store this data in a single file. The file is stored on the coordinating server.
Implement logic on the coordinating server to keep track of which computer has a copy of each file segment.
File transfer begins when the application requests the location of each segment from the server, one by one. After receiving the location for a segment, it transfers the segment to the local computer and requests the next one, continuing until the entire file is transferred. After successfully transferring each segment, it informs the server that the segment is now available on that computer and proceeds to the next segment. After transferring each segment, the checksum is verified.

Demonstrate the file transfer across several logical or physical hosts.
Implement changes in the state of the server and client sides using the core of the communication software support.
Use the WinSock library to implement the task.
