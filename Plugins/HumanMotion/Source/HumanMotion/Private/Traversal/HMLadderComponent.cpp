// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Traversal/HMLadderComponent.h"

FHMLadderShape UHMLadderComponent::MakeShape() const
{
	FHMLadderShape Shape;
	Shape.Rungs = Rungs;
	for (int32 Index = 0; Rungs.IsEmpty() && Index < NumRungs; ++Index)
	{
		Shape.Rungs.Emplace(0.0, 0.0, FirstRung - Index * RungSpacing);
	}
	Shape.Rungs.Sort([](const FVector& A, const FVector& B) { return A.Z > B.Z; });
	Shape.RungRadius = RungRadius;
	Shape.RungHalfWidth = RungHalfWidth;
	Shape.bEdge = bHasEdge;
	Shape.EdgeOuter = EdgeSpan.X;
	Shape.EdgeInner = EdgeSpan.Y;
	Shape.EdgeTop = EdgeTop;
	Shape.WallX = WallX;
	Shape.TopStand = TopStand;
	Shape.BottomFloor = BottomFloor;
	return Shape;
}
