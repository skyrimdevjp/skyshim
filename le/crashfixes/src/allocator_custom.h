#pragma once

/*typedef uint64_t ChunkHeader;
#define CHUNK_HEADER_SIZE 8
#define MAX_BLOCK_INDEX 65536
#define MAX_BLOCK_GUID 65536
#define MAX_BLOCK_SIZE 65536*/

/*
Chunk header for block:
0-15: block guid
16-31: index in block

63: 0

Chunk header for malloc:
0-15: chunk start offset
16-31: wasted size
32-62: actual size
63: 1
*/

/*struct Block
{
	Block(unsigned int totalSize, unsigned int minSize, unsigned int maxSize)
	{
		static unsigned int highGuid = 0;
		Guid = InterlockedIncrement(&highGuid);
		MinSize = minSize;
		MaxSize = maxSize;
		RequestedSize = totalSize;
		Alignment = 4;
		{
			unsigned int minAlign = maxSize + CHUNK_HEADER_SIZE;
			while (Alignment < minAlign)
				Alignment *= 2;
		}
		RealSize = Alignment;
		Counter = RequestedSize / RealSize;
		if (Counter < 1)
			Counter = 1;
		else if (Counter >= MAX_BLOCK_INDEX)
			Counter = MAX_BLOCK_INDEX - 1;
		TotalSize = (Counter + 1) * RealSize;
		Buffer = malloc(TotalSize);
		Begin = (unsigned int)Buffer;
		Begin += CHUNK_HEADER_SIZE;
		if ((Begin % Alignment) != 0)
			Begin += Alignment - (Begin % Alignment);
		End = Begin + RealSize * Counter;
	}

	~Block()
	{
		if(Buffer)
			free(Buffer);
	}

	unsigned int Guid;

	void Free(unsigned int index)
	{

	}

	unsigned int Allocate(unsigned int requestedSize)
	{

	}

private:
	void * Buffer;
	unsigned int MinSize;
	unsigned int MaxSize;
	unsigned int RealSize;
	unsigned int TotalSize;
	unsigned int RequestedSize;
	unsigned int Counter;
	unsigned int Alignment;
	unsigned int Begin;
	unsigned int End;
};

struct BlockArray
{
	std::list<Block*> Blocks;
	unsigned int BlockSize;
	unsigned int MinSize;
	unsigned int MaxSize;
};

struct Memory
{
	Memory()
	{
		Blocks = (Block**)malloc(sizeof(Block*) * MAX_BLOCK_GUID);
		memset(Blocks, 0, sizeof(Block*) * MAX_BLOCK_GUID);

		UsedMemory = 0;
		WastedMemory = sizeof(Block*) * MAX_BLOCK_GUID + sizeof(Memory);

		memset(Sizes, 0, MAX_BLOCK_SIZE * sizeof(BlockArray*));
	}

	~Memory()
	{
		if (Blocks)
		{
			for (int i = 0; i < MAX_BLOCK_GUID; i++)
			{
				if (Blocks[i])
					delete Blocks[i];
			}
			free(Blocks);
		}

		for (auto a : _sizes)
			delete a;
	}

	unsigned int Allocate(unsigned int size, unsigned int align)
	{

	}

	void Free(unsigned int ptr)
	{

	}

	unsigned int Reallocate(unsigned int ptr, unsigned int size, unsigned int align)
	{

	}

private:
	void Setup(unsigned int blockSize, unsigned int minSize, unsigned int maxSize)
	{
		BlockArray * arr = new BlockArray();
		arr->BlockSize = blockSize;
		arr->MinSize = minSize;
		arr->MaxSize = maxSize;
		_sizes.push_back(arr);

		for (int i = minSize; i <= maxSize; i++)
		{
			if (Sizes[i] != NULL)
				TODO();

			Sizes[i] = arr;
		}
	}

	std::mutex Locker;
	Block ** Blocks;
	unsigned int UsedMemory;
	unsigned int WastedMemory;
	BlockArray * Sizes[MAX_BLOCK_SIZE];
	std::list<BlockArray*> _sizes;
};*/
